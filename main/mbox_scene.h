// main/mbox_scene.h
// 120x160 逻辑像素八音盒场景渲染器(纯整数,无 LVGL/ESP-IDF 依赖,可 host 测试)。
// 负责:5x7 像素字体、冬季场景、玻璃罩里旋转的挂饰、暖金木底座与发条钥匙、
// 4 套圣诞主题配色,以及顶部曲序/电量、底部状态/提示信息。
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "mbox_snow.h"

#define MBOX_SCENE_W 120
#define MBOX_SCENE_H 160
#define MBOX_THEME_COUNT 4
#define MBOX_TITLE_LINE_MAX 18
#define MBOX_TEXT_LINE_MAX 19

// 主题基础样式与玻璃罩内挂饰
typedef enum {
    MBOX_BASE_WOOD = 0,
    MBOX_BASE_CANDY,
    MBOX_BASE_HEARTH,
    MBOX_BASE_ICE,
} mbox_base_style_t;

typedef enum {
    MBOX_ORN_TREE = 0,
    MBOX_ORN_REINDEER,
    MBOX_ORN_GIFT,
    MBOX_ORN_SNOWMAN,
    MBOX_ORN_CANDLE,
    MBOX_ORN_WREATH,
    MBOX_ORN_CRYSTAL,
    MBOX_ORN_PENGUIN,
    // 参考《八音盒里的平安夜》的礼物造型(圣诞袜/姜饼人/拐杖糖/手套/雪橇/圣诞老人/热可可)。
    MBOX_ORN_STOCKING,
    MBOX_ORN_GINGERBREAD,
    MBOX_ORN_CANDY_CANE,
    MBOX_ORN_MITTENS,
    MBOX_ORN_SLEIGH,
    MBOX_ORN_SANTA,
    MBOX_ORN_COCOA,
    MBOX_ORN_COUNT,
} mbox_ornament_t;

typedef struct {
    const char *name;
    uint16_t pal[16]; // RGB565;索引语义见 mbox_scene.c
    uint8_t base_style;
    uint8_t sky_fx; // 0=星空,1=星光+极光,2=炉火余烬
} mbox_theme_t;

extern const mbox_theme_t mbox_themes[MBOX_THEME_COUNT];

// UI 每帧提交给渲染器的只读模型(由 mbox_app 填充)。
typedef struct {
    const char *song_title;
    uint8_t song_index; // 0 基
    uint8_t song_count;
    uint8_t state;      // mbox_state_t: 0 待机 / 1 播放 / 2 暂停
    bool motion_ready;  // 体感可用(可摇一摇上发条)
    bool audio_ok;
    int battery_soc;    // 0..100,或 -1(不可用)
    bool show_wind;     // 临时状态行显示 WOUND +1
    uint8_t theme;      // 选中主题 0..MBOX_THEME_COUNT-1
    bool show_theme;    // 临时状态行显示主题名
    uint8_t volume;     // 0..100,当前音量
    bool show_volume;   // 临时状态行显示 VOL nn%
    int16_t wind_x;     // 最近一次体感风力(Q8,-256..256)
    int16_t wind_y;
} mbox_ui_model_t;

typedef struct {
    mbox_snow_t snow;
    uint32_t rng;
    uint32_t idle_ms;   // 环境动画时钟(暂停时冻结)
    uint32_t anim_ms;   // 机芯动画时钟(仅播放时推进:滚筒/音梳/齿轮/挂饰)
    uint32_t flash_ms;  // 上发条闪光剩余时间
    int16_t wind_sx;    // 平滑后的风力(Q8)
    int16_t wind_sy;
} mbox_scene_t;

void mbox_scene_init(mbox_scene_t *s, uint32_t seed);
void mbox_scene_flash_wind(mbox_scene_t *s);

// 每帧调用一次(dt_ms 建议 20..60)。
void mbox_scene_update(mbox_scene_t *s, const mbox_ui_model_t *m, uint32_t dt_ms);

// 把当前帧画到 120x160 的 RGB565 缓冲(主机端也可直接写 PPM 预览)。
void mbox_scene_draw(const mbox_scene_t *s, const mbox_ui_model_t *m, uint16_t *fb);

// 供测试与布局预算使用:5x7 像素字体的字符串宽度/标题折行。
int mbox_px_text_width(const char *text);
int mbox_px_wrap_title(const char *title, char lines[2][MBOX_TITLE_LINE_MAX + 1]);

// 每首曲目对应的两件罩内礼物(参考《八音盒里的平安夜》的礼物轮换)。
void mbox_scene_ornaments_for_song(uint8_t song_index, uint8_t *a, uint8_t *b);

// 球内固定居中的大圣诞树(35x47,罩内主体) + 绕树公转的小礼物(共有 MBOX_GIFT_COUNT 件)。
// 树的中心 x 恒为 MBOX_TREE_CX,树底落在 MBOX_TREE_BASE_Y;
// 礼物按索引均分 90°,可用 mbox_scene_gift_pos 计算任意时刻的位置与深度。
#define MBOX_GIFT_COUNT 4
#define MBOX_TREE_CX MBOX_DOME_CX
#define MBOX_TREE_BASE_Y 96
#define MBOX_ORBIT_CY 92
#define MBOX_ORBIT_RX 18
#define MBOX_ORBIT_RY 4
void mbox_scene_gift_pos(uint8_t index, uint32_t anim_ms, int *x, int *y, int *depth);
uint8_t mbox_scene_gift_kind(uint8_t song_index, uint8_t index);

// 场景/布局常量(逻辑像素),主机测试与渲染器共用。
#define MBOX_SCENE_CORNER_R 15
#define MBOX_HUD_Y 6
#define MBOX_TITLE_Y1 19
#define MBOX_TITLE_Y2 29
#define MBOX_TITLE_Y_SINGLE 23
#define MBOX_DOME_CX 60
#define MBOX_DOME_CY 75
#define MBOX_DOME_R 34
#define MBOX_DOME_GLOW 5
#define MBOX_BASE_X 23
#define MBOX_BASE_Y 101
#define MBOX_BASE_W 74
#define MBOX_BASE_H 17
#define MBOX_KEY_CX 108
#define MBOX_KEY_CY 110
#define MBOX_KEY_BOSS_X 97
#define MBOX_STATUS_Y 135
#define MBOX_HINT_Y 147
