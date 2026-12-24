// main/mbox_control.h
// 应用状态机(纯逻辑,可 host 测试):IDLE / PLAYING / PAUSED。
//
// 交互(按用户确认的语义):
//   * 短按 OK、摇一摇 -> 上发条。待机时从曲首起播当前曲;播放中不重播,
//     而是追加一遍(最多排队 3 遍);暂停中只有短按 OK 可续播(换曲后从头),
//     摇一摇在手动暂停时不触发上发条。
//   * 长按 OK        -> 播放中暂停;暂停中续播;待机时不动作。
//   * 短按 UP/DOWN   -> 上一首 / 下一首(播放中立即换曲起播;暂停中记下,恢复时从头播)。
//   * 长按 UP/DOWN   -> 播放中:音量 +10% / -10%(0..100 限幅);
//                      暂停/待机中:下一套 / 上一套主题配色。
//   * 曲终(SONG_END)-> 还有排队的发条就自动再播一遍,否则回到 IDLE。
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define MBOX_REPEAT_MAX 3u
#define MBOX_VOLUME_STEP 10u

typedef enum {
    MBOX_ST_IDLE = 0,
    MBOX_ST_PLAYING,
    MBOX_ST_PAUSED,
} mbox_state_t;

typedef enum {
    MBOX_EV_OK_CLICK = 0,
    MBOX_EV_OK_LONG,
    MBOX_EV_UP_CLICK,
    MBOX_EV_DOWN_CLICK,
    MBOX_EV_UP_LONG,
    MBOX_EV_DOWN_LONG,
    MBOX_EV_SHAKE,
    MBOX_EV_SONG_END,
} mbox_event_t;

typedef enum {
    MBOX_ACT_NONE = 0,
    MBOX_ACT_PLAY_FROM_START, // 换曲/曲终续播:从曲首播放当前曲目
    MBOX_ACT_WIND,            // 播放中上发条:追加一遍,不打断当前播放
    MBOX_ACT_PAUSE,
    MBOX_ACT_RESUME,
    MBOX_ACT_STOP,   // 曲终或静默停止
    MBOX_ACT_THEME,  // 主题已切换(读 control->theme)
    MBOX_ACT_VOLUME, // 音量为播放中长按 UP/DOWN 调节(action.volume 为新值)
} mbox_act_kind_t;

typedef struct {
    mbox_act_kind_t kind;
    uint8_t song_index;
    uint8_t theme;
    uint8_t volume;
    bool wound; // 本次动作由"上发条"触发:用于发条动画/棘轮音效/提示
} mbox_action_t;

typedef struct {
    mbox_state_t state;
    uint8_t song_index;
    uint8_t volume; // 0..100,播放中长按 UP/DOWN 以 10% 步进调节
    uint8_t theme;  // 0..MBOX_THEME_COUNT-1
    uint8_t queued_repeats; // 播放中上发条排队的额外遍数 0..MBOX_REPEAT_MAX
    bool restart_on_resume;
} mbox_control_t;

void mbox_control_init(mbox_control_t *c, uint8_t song_index, uint8_t volume);

mbox_action_t mbox_control_handle(mbox_control_t *c, mbox_event_t event);
