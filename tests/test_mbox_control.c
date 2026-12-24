// tests/test_mbox_control.c —— 应用状态机(按键 + 摇一摇语义)与分级休眠计时。
#include <stdio.h>

#include "mbox_control.h"
#include "mbox_power.h"
#include "mbox_scene.h"
#include "mbox_songs.h"

#define CHECK(cond)                                                                  \
    do {                                                                             \
        if (!(cond)) {                                                               \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            return 1;                                                                \
        }                                                                            \
    } while (0)

static mbox_action_t act(mbox_control_t *c, mbox_event_t e)
{
    return mbox_control_handle(c, e);
}

int main(void)
{
    mbox_control_t c;
    mbox_control_init(&c, 0, 70);
    CHECK(c.state == MBOX_ST_IDLE);
    CHECK(c.song_index == 0);
    CHECK(c.volume == 70);
    CHECK(c.theme == 0 && c.queued_repeats == 0);

    // 初始化时的非法参数回落到默认值。
    mbox_control_init(&c, 200, 250);
    CHECK(c.song_index == 0 && c.volume == 70);
    mbox_control_init(&c, 3, 40);
    CHECK(c.song_index == 3 && c.volume == 40);

    // 待机短按 OK:上发条 → 从曲首播放当前曲目。
    mbox_action_t a = act(&c, MBOX_EV_OK_CLICK);
    CHECK(c.state == MBOX_ST_PLAYING);
    CHECK(a.kind == MBOX_ACT_PLAY_FROM_START && a.song_index == 3 && a.wound);

    // 播放中短按 OK:不重播,追加一遍(排队);连按最多排队 3 遍。
    a = act(&c, MBOX_EV_OK_CLICK);
    CHECK(c.state == MBOX_ST_PLAYING && a.kind == MBOX_ACT_WIND && c.queued_repeats == 1 &&
          a.wound);
    a = act(&c, MBOX_EV_SHAKE);
    CHECK(c.state == MBOX_ST_PLAYING && a.kind == MBOX_ACT_WIND && c.queued_repeats == 2);
    a = act(&c, MBOX_EV_OK_CLICK);
    CHECK(a.kind == MBOX_ACT_WIND && c.queued_repeats == 3);
    a = act(&c, MBOX_EV_OK_CLICK);
    CHECK(a.kind == MBOX_ACT_WIND && c.queued_repeats == MBOX_REPEAT_MAX);
    CHECK(c.state == MBOX_ST_PLAYING); // 上发条不打断当前播放

    // 曲终:先消耗排队的发条自动续播一遍;全部消耗完才回待机。
    a = act(&c, MBOX_EV_SONG_END);
    CHECK(c.state == MBOX_ST_PLAYING && a.kind == MBOX_ACT_PLAY_FROM_START && !a.wound);
    CHECK(a.song_index == 3 && c.queued_repeats == MBOX_REPEAT_MAX - 1);
    a = act(&c, MBOX_EV_SONG_END);
    CHECK(c.state == MBOX_ST_PLAYING && a.kind == MBOX_ACT_PLAY_FROM_START);
    a = act(&c, MBOX_EV_SONG_END);
    CHECK(c.state == MBOX_ST_PLAYING && a.kind == MBOX_ACT_PLAY_FROM_START);
    a = act(&c, MBOX_EV_SONG_END);
    CHECK(c.state == MBOX_ST_IDLE && a.kind == MBOX_ACT_STOP && c.queued_repeats == 0);
    a = act(&c, MBOX_EV_SONG_END);
    CHECK(c.state == MBOX_ST_IDLE && a.kind == MBOX_ACT_NONE);

    // 播放中短按 UP / DOWN:立即换曲并从头起播,环形回绕,并清空旧曲排队。
    act(&c, MBOX_EV_OK_CLICK);
    act(&c, MBOX_EV_OK_CLICK); // queued=1
    a = act(&c, MBOX_EV_UP_CLICK);
    CHECK(c.song_index == 2 && a.kind == MBOX_ACT_PLAY_FROM_START && a.song_index == 2 &&
          !a.wound);
    CHECK(c.queued_repeats == 0);
    c.song_index = 0;
    a = act(&c, MBOX_EV_UP_CLICK);
    CHECK(c.song_index == MBOX_SONG_COUNT - 1 && a.kind == MBOX_ACT_PLAY_FROM_START);
    a = act(&c, MBOX_EV_DOWN_CLICK);
    CHECK(c.song_index == 0 && a.kind == MBOX_ACT_PLAY_FROM_START);

    // 长按 OK:播放中暂停(场景定格),再长按恢复(不重启)。
    a = act(&c, MBOX_EV_OK_LONG);
    CHECK(c.state == MBOX_ST_PAUSED && a.kind == MBOX_ACT_PAUSE && !a.wound);
    a = act(&c, MBOX_EV_OK_LONG);
    CHECK(c.state == MBOX_ST_PLAYING && a.kind == MBOX_ACT_RESUME && !a.wound);

    // 暂停中换曲:只记住新曲,恢复时从新曲曲首开始。
    a = act(&c, MBOX_EV_OK_LONG);
    CHECK(c.state == MBOX_ST_PAUSED);
    a = act(&c, MBOX_EV_DOWN_CLICK);
    CHECK(c.state == MBOX_ST_PAUSED && c.song_index == 1);
    CHECK(a.kind == MBOX_ACT_NONE && c.restart_on_resume);
    a = act(&c, MBOX_EV_OK_LONG);
    CHECK(c.state == MBOX_ST_PLAYING && a.kind == MBOX_ACT_PLAY_FROM_START);
    CHECK(a.song_index == 1 && !c.restart_on_resume);

    // 暂停中短按 OK:续播当前进度(不从头重播),且带发条反馈;
    // 手动暂停中摇一摇不自动上发条,状态保持暂停。
    act(&c, MBOX_EV_OK_LONG);
    CHECK(c.state == MBOX_ST_PAUSED);
    a = act(&c, MBOX_EV_SHAKE);
    CHECK(c.state == MBOX_ST_PAUSED && a.kind == MBOX_ACT_NONE && !a.wound);
    a = act(&c, MBOX_EV_OK_CLICK);
    CHECK(c.state == MBOX_ST_PLAYING && a.kind == MBOX_ACT_RESUME && a.wound);
    act(&c, MBOX_EV_OK_LONG);
    a = act(&c, MBOX_EV_OK_LONG); // 长按恢复不是上发条
    CHECK(c.state == MBOX_ST_PLAYING && a.kind == MBOX_ACT_RESUME && !a.wound);
    // 暂停中换曲后再按 OK 上发条:从新曲曲首开始。
    act(&c, MBOX_EV_OK_LONG);
    act(&c, MBOX_EV_DOWN_CLICK);
    a = act(&c, MBOX_EV_SHAKE);
    CHECK(c.state == MBOX_ST_PAUSED && a.kind == MBOX_ACT_NONE);
    a = act(&c, MBOX_EV_OK_CLICK);
    CHECK(c.state == MBOX_ST_PLAYING && a.kind == MBOX_ACT_PLAY_FROM_START && a.wound);
    CHECK(a.song_index == 2 && !c.restart_on_resume);

    // 待机中长按 OK 不动作(主题已改由长按 UP/DOWN 切换)。
    c.state = MBOX_ST_IDLE;
    a = act(&c, MBOX_EV_OK_LONG);
    CHECK(c.state == MBOX_ST_IDLE && a.kind == MBOX_ACT_NONE);

    // 待机中换曲不发声。
    c.song_index = 0;
    a = act(&c, MBOX_EV_DOWN_CLICK);
    CHECK(c.state == MBOX_ST_IDLE && c.song_index == 1 && a.kind == MBOX_ACT_NONE);

    // 长按 UP / DOWN:待机/暂停中正向/反向循环切主题。
    CHECK(c.theme == 0);
    a = act(&c, MBOX_EV_UP_LONG);
    CHECK(c.state == MBOX_ST_IDLE && a.kind == MBOX_ACT_THEME && a.theme == 1);
    a = act(&c, MBOX_EV_DOWN_LONG);
    CHECK(a.kind == MBOX_ACT_THEME && a.theme == 0);
    a = act(&c, MBOX_EV_DOWN_LONG);
    CHECK(a.kind == MBOX_ACT_THEME && a.theme == MBOX_THEME_COUNT - 1);
    for (int i = 0; i < MBOX_THEME_COUNT; ++i) {
        a = act(&c, MBOX_EV_UP_LONG);
        CHECK(a.kind == MBOX_ACT_THEME);
    }
    CHECK(c.theme == MBOX_THEME_COUNT - 1);
    act(&c, MBOX_EV_UP_LONG);
    CHECK(c.theme == 0);

    // 摇一摇从待机直接上发条;播放中的摇一摇只追加一遍。
    a = act(&c, MBOX_EV_SHAKE);
    CHECK(c.state == MBOX_ST_PLAYING && a.kind == MBOX_ACT_PLAY_FROM_START && a.wound);
    CHECK(a.song_index == 1);
    a = act(&c, MBOX_EV_SHAKE);
    CHECK(a.kind == MBOX_ACT_WIND && c.queued_repeats == 1 && a.wound);

    // 播放中长按 UP/DOWN:以 10% 步进调节音量,不切主题。
    CHECK(c.state == MBOX_ST_PLAYING);
    const uint8_t theme_before_vol = c.theme;
    const uint8_t vol_before = c.volume;
    a = act(&c, MBOX_EV_UP_LONG);
    CHECK(a.kind == MBOX_ACT_VOLUME && a.volume == (uint8_t)(vol_before + 10));
    CHECK(c.volume == (uint8_t)(vol_before + 10) && c.theme == theme_before_vol);
    a = act(&c, MBOX_EV_DOWN_LONG);
    CHECK(a.kind == MBOX_ACT_VOLUME && a.volume == vol_before);
    CHECK(c.volume == vol_before && c.theme == theme_before_vol);
    // 音量上下限:0..100 限幅。
    c.volume = 95;
    a = act(&c, MBOX_EV_UP_LONG);
    CHECK(a.kind == MBOX_ACT_VOLUME && a.volume == 100 && c.volume == 100);
    a = act(&c, MBOX_EV_UP_LONG);
    CHECK(a.kind == MBOX_ACT_VOLUME && a.volume == 100 && c.volume == 100);
    c.volume = 5;
    a = act(&c, MBOX_EV_DOWN_LONG);
    CHECK(a.kind == MBOX_ACT_VOLUME && a.volume == 0 && c.volume == 0);
    a = act(&c, MBOX_EV_DOWN_LONG);
    CHECK(a.kind == MBOX_ACT_VOLUME && a.volume == 0 && c.volume == 0); // 仍为 0,不环绕
    c.volume = 70;

    // 暂停中长按 UP/DOWN:切换主题,不改变音量。
    a = act(&c, MBOX_EV_OK_LONG);
    CHECK(c.state == MBOX_ST_PAUSED);
    const uint8_t paused_theme = c.theme;
    const uint8_t paused_vol = c.volume;
    a = act(&c, MBOX_EV_UP_LONG);
    CHECK(c.state == MBOX_ST_PAUSED && a.kind == MBOX_ACT_THEME);
    CHECK(a.theme == (uint8_t)((paused_theme + 1) % MBOX_THEME_COUNT));
    CHECK(c.volume == paused_vol && c.theme != paused_theme);
    a = act(&c, MBOX_EV_DOWN_LONG);
    CHECK(c.state == MBOX_ST_PAUSED && a.kind == MBOX_ACT_THEME);
    CHECK(c.theme == paused_theme && c.volume == paused_vol);

    // 空指针防御。
    CHECK(mbox_control_handle(NULL, MBOX_EV_OK_CLICK).kind == MBOX_ACT_NONE);

    // --- 分级空闲省电 ---
    CHECK(mbox_power_step(0, false) == MBOX_POWER_KEEP);
    CHECK(mbox_power_step(MBOX_POWER_DIM_AFTER_MS - 1, false) == MBOX_POWER_KEEP);
    CHECK(mbox_power_step(MBOX_POWER_DIM_AFTER_MS, false) == MBOX_POWER_DIM);
    // 只调暗一次:dimmed 置位后保持 KEEP 直到息屏门限。
    CHECK(mbox_power_step(MBOX_POWER_DIM_AFTER_MS + 5000, true) == MBOX_POWER_KEEP);
    CHECK(mbox_power_step(MBOX_POWER_OFF_AFTER_MS - 1, true) == MBOX_POWER_KEEP);
    CHECK(mbox_power_step(MBOX_POWER_OFF_AFTER_MS, true) == MBOX_POWER_OFF);
    CHECK(mbox_power_step(MBOX_POWER_OFF_AFTER_MS + 60000, false) == MBOX_POWER_OFF);
    CHECK(MBOX_POWER_BRIGHT_DIM >= 15 && MBOX_POWER_BRIGHT_DIM <= 20);
    CHECK(MBOX_POWER_BRIGHT_NORMAL >= 60 && MBOX_POWER_BRIGHT_NORMAL <= 70);
    CHECK(MBOX_POWER_DIM_AFTER_MS >= 30000 && MBOX_POWER_DIM_AFTER_MS <= 60000);
    CHECK(MBOX_POWER_OFF_AFTER_MS >= 120000 && MBOX_POWER_OFF_AFTER_MS <= 300000);

    printf("test_mbox_control: PASS\n");
    return 0;
}
