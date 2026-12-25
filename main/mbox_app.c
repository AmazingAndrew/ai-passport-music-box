// main/mbox_app.c
// 应用层实现:
//   * 按键回调只做入队;所有状态机/UI/音频命令都在这里的主循环或任务里处理。
//   * 音频任务(优先级 6,高于 LVGL)负责合成与写 I2S;motion / 电量各一个 worker。
//   * 统一事件:按键与摇一摇送入同一个状态机(mbox_control)。
//   * 分级省电:播放中视为持续活动,不调暗/不息屏;待机 45 s 调暗、120 s 息屏停音;
//     暂停 45 s 调暗、120 s 息屏但保留暂停恢复点(音频挂起、codec 休眠);
//     任意键或显著摇晃唤醒,唤醒按键被消费、体感重新校准。
#include "mbox_app.h"

#include <stdio.h>
#include <string.h>

#include "bsp_audio.h"
#include "bsp_battery.h"
#include "bsp_button.h"
#include "bsp_display.h"
#include "bsp_i2c.h"
#include "bsp_motion.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lvgl.h"
#include "nvs.h"
#include "nvs_flash.h"

#include "mbox_control.h"
#include "mbox_motion.h"
#include "mbox_pacing.h"
#include "mbox_player.h"
#include "mbox_power.h"
#include "mbox_session.h"
#include "mbox_songs.h"
#include "mbox_ui.h"
#include "mbox_wake.h"
#include "mbox_wind.h"

static const char *TAG = "mbox";

#define MBOX_SAMPLE_RATE 16000
#define AUDIO_CHUNK 1024

// 240x320 全屏图像每帧要经 LVGL 拉伸 + 80MHz SPI 分条刷屏,约 40ms。
// 原 50ms(20fps)时刷屏占用约 80% CPU，叠加音频/体感/主循环后无 IDLE 窗口，
// 真机触发 task_wdt(IDLE CPU0 未喂狗，占用者 taskLVGL)。改为 100ms(10fps)，
// 每帧留出约 60ms 休眠；再配合 mbox_pacing_sleep_ms 在超帧时不追帧、强制睡满
// 一个周期，保证 IDLE 每 5s 看门狗窗口内都能获得调度。动画仍按实际毫秒推进。
#define UI_TICK_MS 100
#define WIND_TOAST_MS 1200
#define THEME_TOAST_MS 1500
#define VOLUME_TOAST_MS 1500
#define VOLUME_DEFAULT 70

// 事件队列项:高 16 位类型,低 16 位负载。
#define APP_EV_BTN 1u
#define APP_EV_SONG_END 2u
#define APP_EV_MAKE(type, payload) (((uint32_t)(type) << 16) | ((uint32_t)(payload) & 0xFFFFu))
#define APP_EV_TYPE(item) ((item) >> 16)

// ---------------------------------------------------------------------------
// 共享状态
// ---------------------------------------------------------------------------
static QueueHandle_t s_input_q;  // 按键 / 曲终事件
static QueueHandle_t s_audio_q;  // 音频命令
static SemaphoreHandle_t s_audio_suspended;

static volatile int s_audio_status; // 0=初始化中 1=可用 2=失败
static volatile int s_batt_soc = -1;

typedef struct {
    int16_t wind_x, wind_y;
    uint32_t shake_seq;
    bool ready;     // 校准完成且样本新鲜
    bool degraded;  // 校准超时 / 样本断流
    bool available; // 芯片存在且初始化成功
} motion_pub_t;

static motion_pub_t s_motion_pub;
static portMUX_TYPE s_motion_mux = portMUX_INITIALIZER_UNLOCKED;
static volatile bool s_motion_recal;

typedef enum {
    AUDIO_CMD_PLAY = 1,
    AUDIO_CMD_PAUSE,
    AUDIO_CMD_RESUME,
    AUDIO_CMD_STOP,
    AUDIO_CMD_SUSPEND,
    AUDIO_CMD_WAKE,
    AUDIO_CMD_VOLUME,
    AUDIO_CMD_WIND, // 上发条棘轮音效(与播放/续播可同时触发)
} audio_cmd_kind_t;

typedef struct {
    uint8_t kind;
    uint8_t song;
    uint8_t volume;
} audio_cmd_t;

// 音频任务内部状态(仅音频任务访问)
static mbox_player_t s_player;
static mbox_wind_t s_wind;
static bool s_audio_awake = true;
static bool s_song_end_reported;

// 应用主循环状态
static mbox_control_t s_ctrl;
static mbox_wake_guard_t s_wake;
static bool s_display_ok;
static bool s_screen_on = true;
static bool s_dimmed = false;
static int s_backlight = -1;
static int64_t s_last_activity_ms;
static uint32_t s_seen_shake_seq;
static uint32_t s_wind_toast_ms;
static uint32_t s_theme_toast_ms;
static uint32_t s_volume_toast_ms;
static int64_t s_last_frame_ms;
static uint8_t s_saved_volume;
static uint8_t s_saved_song;
static uint8_t s_saved_theme;

static int64_t now_ms(void)
{
    return esp_timer_get_time() / 1000;
}

// ---------------------------------------------------------------------------
// 配置持久化(NVS:namespace "mbox",schema v4:6 首曲库;v1/v2/v3 自动迁移索引)
// ---------------------------------------------------------------------------
#define NVS_NS "mbox"

static void config_load(uint8_t *volume, uint8_t *song, uint8_t *theme)
{
    *volume = VOLUME_DEFAULT;
    *song = 0;
    *theme = 0;

    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "nvs 需要擦除重建: %s", esp_err_to_name(err));
        err = nvs_flash_erase();
        if (err == ESP_OK) err = nvs_flash_init();
    }
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "nvs 初始化失败,使用默认配置: %s", esp_err_to_name(err));
        return;
    }

    nvs_handle_t h;
    err = nvs_open(NVS_NS, NVS_READONLY, &h);
    if (err == ESP_ERR_NVS_NOT_FOUND) return; // 首次上电:使用默认值并随后重写
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "nvs 打开失败: %s", esp_err_to_name(err));
        return;
    }
    uint8_t ver = 0, vol = 0, sidx = 0, th = 0;
    const bool ver_ok = nvs_get_u8(h, "ver", &ver) == ESP_OK &&
                        ver >= 1u && ver <= MBOX_NVS_VER;
    const uint8_t max_song = (ver == MBOX_NVS_VER) ? (uint8_t)MBOX_SONG_COUNT
                             : (ver == MBOX_NVS_V3_VER) ? (uint8_t)MBOX_V3_SONG_COUNT
                                                        : (uint8_t)MBOX_LEGACY_SONG_COUNT;
    const bool base_ok = ver_ok &&
                         nvs_get_u8(h, "volume", &vol) == ESP_OK && vol <= 100 &&
                         nvs_get_u8(h, "song", &sidx) == ESP_OK && sidx < max_song;
    const bool theme_ok = nvs_get_u8(h, "theme", &th) == ESP_OK && th < MBOX_THEME_COUNT;
    nvs_close(h);
    if (base_ok) {
        // 音量调节已取消:忽略旧固件保存的音量(可能是 0),一律使用固定默认值,
        // 否则升级后会"无声且没有任何入口调回来"。vol 仅参与合法性校验。
        (void)vol;
        *volume = VOLUME_DEFAULT;
        *song = mbox_session_map_song(ver, sidx, MBOX_SONG_COUNT);
        if (ver >= 2u && theme_ok) *theme = th; // v1 无 theme 字段 → 默认雪夜
        if (ver < MBOX_NVS_VER) {
            ESP_LOGI(TAG, "nvs v%u 迁移到 v%u:song %u -> %u", (unsigned)ver,
                     (unsigned)MBOX_NVS_VER, (unsigned)sidx, (unsigned)*song);
        }
    } else {
        ESP_LOGW(TAG, "nvs 配置无效或版本不符,回落到默认值");
    }
}

static void config_save(uint8_t volume, uint8_t song, uint8_t theme)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &h);
    if (err == ESP_OK) {
        err = nvs_set_u8(h, "ver", MBOX_NVS_VER);
        if (err == ESP_OK) err = nvs_set_u8(h, "volume", volume);
        if (err == ESP_OK) err = nvs_set_u8(h, "song", song);
        if (err == ESP_OK) err = nvs_set_u8(h, "theme", theme);
        if (err == ESP_OK) err = nvs_commit(h);
        nvs_close(h);
    }
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "nvs 保存失败: %s", esp_err_to_name(err));
    }
}

// ---------------------------------------------------------------------------
// 音频任务
// ---------------------------------------------------------------------------
static void audio_apply(const audio_cmd_t *c)
{
    switch ((audio_cmd_kind_t)c->kind) {
    case AUDIO_CMD_PLAY:
        mbox_player_select(&s_player, &mbox_songs[c->song < MBOX_SONG_COUNT ? c->song : 0]);
        s_song_end_reported = false;
        if (!mbox_player_start(&s_player)) s_song_end_reported = true;
        break;
    case AUDIO_CMD_PAUSE:
        mbox_player_pause(&s_player);
        break;
    case AUDIO_CMD_RESUME:
        mbox_player_resume(&s_player);
        break;
    case AUDIO_CMD_STOP:
        mbox_player_stop(&s_player);
        s_song_end_reported = false;
        break;
    case AUDIO_CMD_SUSPEND:
        s_audio_awake = false;
        if (s_audio_suspended) xSemaphoreGive(s_audio_suspended);
        break;
    case AUDIO_CMD_WAKE:
        s_audio_awake = true;
        break;
    case AUDIO_CMD_VOLUME:
        bsp_audio_set_volume(c->volume);
        break;
    case AUDIO_CMD_WIND:
        mbox_wind_trigger(&s_wind);
        break;
    default:
        break;
    }
}

static void audio_drain(void)
{
    audio_cmd_t c;
    while (s_audio_q && xQueueReceive(s_audio_q, &c, 0) == pdTRUE) audio_apply(&c);
}

static void audio_task(void *arg)
{
    (void)arg;
    static int16_t chunk[AUDIO_CHUNK];
    mbox_player_init(&s_player, MBOX_SAMPLE_RATE);
    mbox_wind_init(&s_wind);

    int status = 2;
    esp_err_t err = bsp_audio_init();
    if (err == ESP_OK) err = bsp_audio_set_format(MBOX_SAMPLE_RATE, 16, 1);
    if (err == ESP_OK) {
        status = 1;
        bsp_audio_set_volume(s_ctrl.volume);
    } else {
        ESP_LOGE(TAG, "音频初始化失败: %s", esp_err_to_name(err));
    }
    s_audio_status = status;

    for (;;) {
        audio_drain();
        if (status != 1) {
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }
        if (!s_audio_awake) {
            audio_cmd_t c;
            if (xQueueReceive(s_audio_q, &c, portMAX_DELAY) == pdTRUE) audio_apply(&c);
            continue;
        }

        mbox_player_render(&s_player, chunk, AUDIO_CHUNK);
        mbox_wind_render(&s_wind, chunk, AUDIO_CHUNK);
        if (mbox_player_is_finished(&s_player) && !s_song_end_reported) {
            s_song_end_reported = true;
            uint32_t item = APP_EV_MAKE(APP_EV_SONG_END, 0);
            if (s_input_q) xQueueSend(s_input_q, &item, 0);
        }
        err = bsp_audio_write(chunk, sizeof(chunk));
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "音频写入失败: %s", esp_err_to_name(err));
            s_audio_status = 2;
            status = 2;
        }
    }
}

static void audio_send(const audio_cmd_t *c)
{
    if (!s_audio_q) return;
    if (xQueueSend(s_audio_q, c, pdMS_TO_TICKS(20)) != pdTRUE) {
        ESP_LOGW(TAG, "音频命令队列入队超时 kind=%u", (unsigned)c->kind);
    }
}

// ---------------------------------------------------------------------------
// 体感任务
// ---------------------------------------------------------------------------
static void motion_publish(const mbox_motion_out_t *out, bool available, bool fresh)
{
    taskENTER_CRITICAL(&s_motion_mux);
    s_motion_pub.available = available;
    if (out) {
        s_motion_pub.wind_x = out->wind_x;
        s_motion_pub.wind_y = out->wind_y;
        s_motion_pub.ready = fresh; // 只要有新鲜样本就能摇一摇(不要求已校准)
        s_motion_pub.degraded = out->degraded;
        if (out->shaken) s_motion_pub.shake_seq++;
    } else {
        s_motion_pub.wind_x = 0;
        s_motion_pub.wind_y = 0;
        s_motion_pub.ready = false;
        s_motion_pub.degraded = true;
    }
    taskEXIT_CRITICAL(&s_motion_mux);
}

static void motion_publish_unavailable(void)
{
    taskENTER_CRITICAL(&s_motion_mux);
    s_motion_pub.available = false;
    s_motion_pub.ready = false;
    s_motion_pub.degraded = false;
    s_motion_pub.wind_x = 0;
    s_motion_pub.wind_y = 0;
    taskEXIT_CRITICAL(&s_motion_mux);
}

static void motion_task(void *arg)
{
    (void)arg;
    bool has_gyro = true;
    esp_err_t err = bsp_motion_init(BSP_MOTION_ACCEL_GYRO);
    if (err != ESP_OK) {
        // 六轴初始化失败后先清理,再退回三轴;两种都没有(NOT_FOUND)即标准版。
        ESP_LOGW(TAG, "六轴体感初始化失败(%s),尝试仅加速度计", esp_err_to_name(err));
        (void)bsp_motion_deinit();
        has_gyro = false;
        err = bsp_motion_init(BSP_MOTION_ACCEL);
    }
    if (err != ESP_OK) {
        // 标准版没有该芯片:正常路径,只记录一条 INFO。
        ESP_LOGI(TAG, "体感不可用(%s),按标准版三键运行", esp_err_to_name(err));
        motion_publish_unavailable();
        vTaskDelete(NULL);
        return;
    }
    ESP_LOGI(TAG, "体感传感器就绪: %s", has_gyro ? "ACCEL+GYRO" : "ACCEL");

    mbox_motion_t filt;
    mbox_motion_init(&filt, has_gyro);
    uint32_t last_ts = 0;
    bool have_ts = false;
    bool logged_stream = false;
    int64_t last_fresh_ms = now_ms();

    TickType_t last_wake = xTaskGetTickCount();
    for (;;) {
        // 息屏也按正常周期采样:摇一摇必须能在息屏时唤醒并上发条。
        // 不放慢到 40 ms,避免短暂摇动落在两次采样之间而漏判。
        const uint32_t period_ms = 25u;
        if (s_motion_recal) {
            s_motion_recal = false;
            const int64_t cooldown_until = filt.cooldown_until;
            mbox_motion_init(&filt, has_gyro);
            // 唤醒来自摇晃时不能因重新校准清掉正在进行的上发条冷却。
            if (now_ms() < cooldown_until) filt.cooldown_until = cooldown_until;
            have_ts = false;
            last_fresh_ms = now_ms();
            ESP_LOGI(TAG, "体感重新校准");
        }
        bsp_motion_sample_t sample;
        err = bsp_motion_read(&sample);
        const int64_t t = now_ms();
        if (err == ESP_OK) {
            if (!have_ts || sample.timestamp != last_ts) {
                have_ts = true;
                last_ts = sample.timestamp;
                last_fresh_ms = t;
                if (!logged_stream) {
                    ESP_LOGI(TAG, "体感采样流就绪: accel=(%d,%d,%d) gyro=%s",
                             sample.accel[0], sample.accel[1], sample.accel[2],
                             has_gyro ? "on" : "off");
                    logged_stream = true;
                }
                mbox_motion_out_t out = mbox_motion_feed(&filt, t, sample.accel,
                                                         has_gyro ? sample.gyro : NULL);
                if (out.shaken) ESP_LOGI(TAG, "motion shake detected");
                motion_publish(&out, true, true);
            }
        } else if (err != ESP_ERR_NOT_FINISHED) {
            ESP_LOGW(TAG, "体感采样失败: %s", esp_err_to_name(err));
        }
        if (t - last_fresh_ms > 500) {
            // 500 ms 没有新样本:体感降级为不可用,不阻塞按键。
            mbox_motion_out_t stale = { 0 };
            stale.degraded = true;
            motion_publish(&stale, true, false);
        }
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(period_ms));
    }
}

// ---------------------------------------------------------------------------
// 电量任务
// ---------------------------------------------------------------------------
static void battery_task(void *arg)
{
    (void)arg;
    esp_err_t err = bsp_battery_init();
    if (err != ESP_OK) {
        ESP_LOGI(TAG, "电量计不可用(%s),电量显示为 --", esp_err_to_name(err));
        s_batt_soc = -1;
        vTaskDelete(NULL);
        return;
    }
    bool last_on = true;
    uint32_t wait_ms = 0;
    for (;;) {
        const bool on = s_screen_on;
        if (on && !last_on) wait_ms = 0; // 唤醒后立即补读一次
        if (wait_ms == 0) {
            s_batt_soc = bsp_battery_soc();
            wait_ms = mbox_session_battery_interval_ms(on);
        }
        last_on = on;
        const uint32_t step = (wait_ms < 500u) ? wait_ms : 500u;
        vTaskDelay(pdMS_TO_TICKS(step));
        wait_ms -= step;
    }
}

// ---------------------------------------------------------------------------
// 显示 / 背光
// ---------------------------------------------------------------------------
static void backlight_set(int percent)
{
    if (!s_display_ok) return;
    if (s_backlight == percent) return;
    s_backlight = percent;
    bsp_display_backlight((uint8_t)percent);
}

static void ui_update_now(uint32_t dt)
{
    if (!s_display_ok) return;
    motion_pub_t pub;
    taskENTER_CRITICAL(&s_motion_mux);
    pub = s_motion_pub;
    taskEXIT_CRITICAL(&s_motion_mux);

    const mbox_song_t *song = &mbox_songs[s_ctrl.song_index];
    mbox_ui_model_t m = { 0 };
    m.song_title = song->name;
    m.song_index = s_ctrl.song_index;
    m.song_count = MBOX_SONG_COUNT;
    m.state = (uint8_t)s_ctrl.state;
    m.motion_ready = pub.available && pub.ready;
    m.audio_ok = s_audio_status != 2;
    m.battery_soc = s_batt_soc;
    m.wind_x = pub.wind_x;
    m.wind_y = pub.wind_y;
    m.show_wind = s_wind_toast_ms > 0;
    m.theme = s_ctrl.theme;
    m.show_theme = s_theme_toast_ms > 0;
    m.volume = s_ctrl.volume;
    m.show_volume = s_volume_toast_ms > 0;

    if (!bsp_lvgl_lock(30)) return;
    mbox_ui_update(&m, dt);
    bsp_lvgl_unlock();
}

// ---------------------------------------------------------------------------
// 应用事件与动作
// ---------------------------------------------------------------------------
static void wake_screen(int64_t now)
{
    if (s_screen_on) return;
    s_screen_on = true;
    s_dimmed = false;
    s_last_activity_ms = now;
    s_last_frame_ms = now;
    if (s_audio_status == 1) {
        esp_err_t err = bsp_audio_wake();
        if (err != ESP_OK) ESP_LOGW(TAG, "音频唤醒失败: %s", esp_err_to_name(err));
    }
    audio_cmd_t c = { .kind = AUDIO_CMD_WAKE };
    audio_send(&c);
    s_motion_recal = true; // 息屏唤醒后重新校准
    backlight_set(MBOX_POWER_BRIGHT_NORMAL);
    ESP_LOGI(TAG, "屏幕唤醒");
}

// 调暗状态下有交互时立即恢复 100% 背光;调暗不是息屏,按键仍照常处理。
static void restore_dimmed_backlight(void)
{
    if (!s_dimmed) return;
    s_dimmed = false;
    backlight_set(MBOX_POWER_BRIGHT_NORMAL);
}

static void enter_screen_off(int64_t now)
{
    (void)now;
    if (!s_screen_on) return;
    const bool keep_pause = (s_ctrl.state == MBOX_ST_PAUSED);
    if (keep_pause) {
        // 暂停息屏:不发送 STOP,保留 s_player 的暂停位置与状态机 PAUSED;
        // 只挂起音频任务并休眠 codec,唤醒后可原位续播。
        ESP_LOGI(TAG, "息屏:保留暂停恢复点并休眠 codec");
    } else {
        ESP_LOGI(TAG, "息屏:停音并休眠 codec");
        if (s_ctrl.state != MBOX_ST_IDLE) {
            s_ctrl.state = MBOX_ST_IDLE;
            s_ctrl.restart_on_resume = false;
        }
        s_ctrl.queued_repeats = 0;
        audio_cmd_t c = { .kind = AUDIO_CMD_STOP };
        audio_send(&c);
        vTaskDelay(pdMS_TO_TICKS(120)); // 让已排队的音符尽快走完,再停 DMA 写入
    }

    audio_cmd_t s = { .kind = AUDIO_CMD_SUSPEND };
    audio_send(&s);
    if (s_audio_suspended) xSemaphoreTake(s_audio_suspended, pdMS_TO_TICKS(300));
    if (s_audio_status == 1) {
        esp_err_t err = bsp_audio_sleep();
        if (err != ESP_OK) ESP_LOGW(TAG, "音频休眠失败: %s", esp_err_to_name(err));
    }
    backlight_set(0);
    s_screen_on = false;
    s_dimmed = false;
}

// 真正"上发条"时的统一反馈:发条转动动画 + WOUND +1 + 棘轮音效。
// 换曲/曲终续播也会返回 PLAY_FROM_START,但没有 a->wound,不应触发。
static void wind_feedback(void)
{
    if (s_display_ok && bsp_lvgl_lock(30)) {
        mbox_ui_flash_wind();
        bsp_lvgl_unlock();
    }
    s_wind_toast_ms = WIND_TOAST_MS;
    audio_send(&(audio_cmd_t){ .kind = AUDIO_CMD_WIND });
}

static void apply_action(const mbox_action_t *a)
{
    switch (a->kind) {
    case MBOX_ACT_PLAY_FROM_START: {
        audio_cmd_t c = { .kind = AUDIO_CMD_PLAY, .song = a->song_index };
        audio_send(&c);
        if (a->wound) wind_feedback();
        break;
    }
    case MBOX_ACT_WIND:
        // 播放中上发条:不重播当前音,追加一遍并播放棘轮反馈。
        wind_feedback();
        break;
    case MBOX_ACT_PAUSE:
        audio_send(&(audio_cmd_t){ .kind = AUDIO_CMD_PAUSE });
        break;
    case MBOX_ACT_RESUME:
        audio_send(&(audio_cmd_t){ .kind = AUDIO_CMD_RESUME });
        if (a->wound) wind_feedback(); // 暂停中短按 OK 上发条续播
        break;
    case MBOX_ACT_STOP:
        audio_send(&(audio_cmd_t){ .kind = AUDIO_CMD_STOP });
        break;
    case MBOX_ACT_THEME:
        s_theme_toast_ms = THEME_TOAST_MS;
        break;
    case MBOX_ACT_VOLUME:
        audio_send(&(audio_cmd_t){ .kind = AUDIO_CMD_VOLUME, .volume = a->volume });
        s_volume_toast_ms = VOLUME_TOAST_MS;
        break;
    default:
        break;
    }
}

// 按键事件 → 统一状态机事件。返回 false 表示该事件不映射到状态机。
static bool button_to_event(uint8_t btn, mbox_key_ev_t kev, mbox_event_t *out)
{
    if (kev == MBOX_KEY_EV_LONG) {
        if (btn == BSP_BTN_OK) { *out = MBOX_EV_OK_LONG; return true; }
        if (btn == BSP_BTN_UP) { *out = MBOX_EV_UP_LONG; return true; }
        if (btn == BSP_BTN_DOWN) { *out = MBOX_EV_DOWN_LONG; return true; }
        return false;
    }
    if (kev == MBOX_KEY_EV_CLICK) {
        if (btn == BSP_BTN_OK) { *out = MBOX_EV_OK_CLICK; return true; }
        if (btn == BSP_BTN_UP) { *out = MBOX_EV_UP_CLICK; return true; }
        if (btn == BSP_BTN_DOWN) { *out = MBOX_EV_DOWN_CLICK; return true; }
        return false;
    }
    return false;
}

static void handle_button_event(uint8_t btn, uint8_t bsp_ev, int64_t now)
{
    mbox_key_ev_t kev;
    switch (bsp_ev) {
    case BSP_BTN_PRESS: kev = MBOX_KEY_EV_PRESS; break;
    case BSP_BTN_CLICK: kev = MBOX_KEY_EV_CLICK; break;
    case BSP_BTN_LONG: kev = MBOX_KEY_EV_LONG; break;
    case BSP_BTN_RELEASE: kev = MBOX_KEY_EV_RELEASE; break;
    default: return; // DOUBLE 等事件本应用不用
    }

    if (!s_screen_on) {
        // 息屏:第一次按键只负责点亮屏幕,整串事件都消费掉。
        wake_screen(now);
        mbox_wake_guard_arm(&s_wake, btn, now);
        if (kev != MBOX_KEY_EV_PRESS) {
            (void)mbox_wake_guard_filter(&s_wake, btn, MBOX_KEY_EV_RELEASE, now);
            (void)mbox_wake_guard_filter(&s_wake, btn, kev, now);
        } else {
            (void)mbox_wake_guard_filter(&s_wake, btn, kev, now);
        }
        return;
    }

    if (mbox_wake_guard_filter(&s_wake, btn, kev, now)) return;

    mbox_event_t ev;
    if (!button_to_event(btn, kev, &ev)) return;

    s_last_activity_ms = now;
    restore_dimmed_backlight();
    mbox_action_t a = mbox_control_handle(&s_ctrl, ev);
    apply_action(&a);
}

static void handle_input(uint32_t item, int64_t now)
{
    const uint32_t type = APP_EV_TYPE(item);
    if (type == APP_EV_BTN) {
        const uint16_t payload = (uint16_t)(item & 0xFFFFu);
        const uint8_t btn = (uint8_t)(payload & 0xFu);
        const uint8_t ev = (uint8_t)((payload >> 4) & 0xFu);
        handle_button_event(btn, ev, now);
    } else if (type == APP_EV_SONG_END) {
        if (s_screen_on) {
            mbox_action_t a = mbox_control_handle(&s_ctrl, MBOX_EV_SONG_END);
            apply_action(&a);
            s_last_activity_ms = now; // 曲终回到待机,重新计空闲
        }
    }
}

static void poll_shake(int64_t now)
{
    motion_pub_t pub;
    taskENTER_CRITICAL(&s_motion_mux);
    pub = s_motion_pub;
    taskEXIT_CRITICAL(&s_motion_mux);

    if (pub.shake_seq == s_seen_shake_seq) return;
    s_seen_shake_seq = pub.shake_seq;
    if (!s_screen_on) {
        // 息屏时的那一下摇晃既唤醒屏幕,也直接上发条,不用再摇第二次。
        wake_screen(now);
    }
    s_last_activity_ms = now;
    restore_dimmed_backlight();
    mbox_action_t a = mbox_control_handle(&s_ctrl, MBOX_EV_SHAKE);
    apply_action(&a);
}

static void maybe_dim_or_off(int64_t now)
{
    if (!s_screen_on) return;
    const int64_t idle = now - s_last_activity_ms;
    switch (mbox_session_screen_step((uint8_t)s_ctrl.state, idle, s_dimmed)) {
    case MBOX_SCREEN_OFF_STOP:
    case MBOX_SCREEN_OFF_HOLD:
        enter_screen_off(now);
        break;
    case MBOX_SCREEN_DIM:
        s_dimmed = true;
        backlight_set(MBOX_POWER_BRIGHT_DIM);
        break;
    default:
        break;
    }
}

static void flush_config_if_idle(void)
{
    if (s_ctrl.state != MBOX_ST_IDLE) return;
    if (s_ctrl.volume == s_saved_volume && s_ctrl.song_index == s_saved_song &&
        s_ctrl.theme == s_saved_theme)
        return;
    config_save(s_ctrl.volume, s_ctrl.song_index, s_ctrl.theme);
    s_saved_volume = s_ctrl.volume;
    s_saved_song = s_ctrl.song_index;
    s_saved_theme = s_ctrl.theme;
}

// BSP 按键回调上下文:只入队,不做任何阻塞或 LVGL 操作。
static void button_cb(bsp_btn_t btn, bsp_btn_ev_t ev, void *user)
{
    (void)user;
    if (!s_input_q) return;
    uint16_t payload = (uint16_t)(((uint8_t)btn & 0xFu) | (((uint8_t)ev & 0xFu) << 4));
    uint32_t item = APP_EV_MAKE(APP_EV_BTN, payload);
    (void)xQueueSend(s_input_q, &item, 0);
}

// ---------------------------------------------------------------------------
// 启动
// ---------------------------------------------------------------------------
void mbox_app_start(void)
{
    s_input_q = xQueueCreate(16, sizeof(uint32_t));
    s_audio_q = xQueueCreate(8, sizeof(audio_cmd_t));
    s_audio_suspended = xSemaphoreCreateBinary();

    uint8_t volume, song, theme;
    config_load(&volume, &song, &theme);
    mbox_control_init(&s_ctrl, song, volume);
    s_ctrl.theme = theme;
    s_saved_volume = s_ctrl.volume;
    s_saved_song = s_ctrl.song_index;
    s_saved_theme = s_ctrl.theme;
    mbox_wake_guard_init(&s_wake);

    s_display_ok = bsp_lvgl_lock(1000);
    if (s_display_ok) {
        mbox_ui_create();
        bsp_lvgl_unlock();
        backlight_set(MBOX_POWER_BRIGHT_NORMAL);
    } else {
        ESP_LOGW(TAG, "LVGL 未就绪,界面不可用");
    }

    if (s_display_ok) ui_update_now(0);

    esp_err_t err = bsp_button_init(button_cb, NULL);
    if (err != ESP_OK) ESP_LOGE(TAG, "按键初始化失败: %s", esp_err_to_name(err));

    xTaskCreate(audio_task, "mbox_audio", 4096, NULL, 6, NULL);
    xTaskCreate(motion_task, "mbox_motion", 4096, NULL, 4, NULL);
    xTaskCreate(battery_task, "mbox_batt", 3072, NULL, 3, NULL);

    s_last_activity_ms = now_ms();
    s_last_frame_ms = s_last_activity_ms;

    for (;;) {
        const int64_t now = now_ms();
        uint32_t frame_dt = (uint32_t)(now - s_last_frame_ms);
        s_last_frame_ms = now;
        if (frame_dt > 200) frame_dt = 200;
        uint32_t item;
        while (xQueueReceive(s_input_q, &item, 0) == pdTRUE) handle_input(item, now);

        poll_shake(now);

        // 轻微的风也视作"正在使用设备",重置空闲计时。
        motion_pub_t pub;
        taskENTER_CRITICAL(&s_motion_mux);
        pub = s_motion_pub;
        taskEXIT_CRITICAL(&s_motion_mux);
        if (s_screen_on &&
            (s_ctrl.state == MBOX_ST_PLAYING || pub.wind_x > 60 || pub.wind_x < -60 ||
             pub.wind_y > 60 || pub.wind_y < -60)) {
            s_last_activity_ms = now;
        }

        maybe_dim_or_off(now);
        flush_config_if_idle();

        if (s_wind_toast_ms > 0) s_wind_toast_ms = s_wind_toast_ms > frame_dt ? s_wind_toast_ms - frame_dt : 0;
        if (s_theme_toast_ms > 0) s_theme_toast_ms = s_theme_toast_ms > frame_dt ? s_theme_toast_ms - frame_dt : 0;
        if (s_volume_toast_ms > 0) s_volume_toast_ms = s_volume_toast_ms > frame_dt ? s_volume_toast_ms - frame_dt : 0;

        if (s_screen_on) {
            ui_update_now(frame_dt);
        }

        // 以"本轮实际工作耗时"补齐帧周期；若工作已超过一个周期，不追赶欠帧，
        // 而是完整休眠一个周期。相比 vTaskDelayUntil 在欠帧时立即返回，这里
        // 保证主循环每轮都以阻塞延时结束，把 CPU 稳定让给 IDLE 任务喂狗。
        const uint32_t work_ms = (uint32_t)(now_ms() - now);
        vTaskDelay(pdMS_TO_TICKS(mbox_pacing_sleep_ms(UI_TICK_MS, work_ms)));
    }
}
