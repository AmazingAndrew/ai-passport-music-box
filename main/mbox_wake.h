// main/mbox_wake.h
// 息屏按键唤醒守卫(纯逻辑,可 host 测试)。
//
// 息屏时按下任意键,第一次按下只负责点亮屏幕,必须把"这次按键"产生的整串
// 事件都吞掉:PRESS -> RELEASE -> (180 ms 后) CLICK,或 PRESS -> LONG -> RELEASE。
// 否则点亮屏幕会顺带切歌/上发条/暂停。守卫在下列时机撤防:
//   * 吞掉 CLICK 之后
//   * 长按的 RELEASE 之后
//   * 超时兜底(例如双击只发 DOUBLE、或没有后续事件)
//   * 撤防前又来了新的 PRESS:视为用户的新操作,不再吞,直接交给应用
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    MBOX_KEY_EV_PRESS = 0,
    MBOX_KEY_EV_CLICK,
    MBOX_KEY_EV_LONG,
    MBOX_KEY_EV_RELEASE,
} mbox_key_ev_t;

typedef struct {
    uint8_t state; // 0=未武装 1=按下中 2=已抬起等 CLICK 3=长按按住中
    uint8_t key;   // 唤醒键
    int64_t until_ms;
} mbox_wake_guard_t;

#define MBOX_WAKE_CLICK_TIMEOUT_MS 450
#define MBOX_WAKE_LONG_TIMEOUT_MS 5000

void mbox_wake_guard_init(mbox_wake_guard_t *g);
void mbox_wake_guard_arm(mbox_wake_guard_t *g, uint8_t key, int64_t now_ms);

// 返回 true 表示事件应被吞掉;false 表示正常派发给应用逻辑。
// 只应把按下类事件(PRESS/CLICK/LONG)和新按键送入;RELEASE 也需送入。
bool mbox_wake_guard_filter(mbox_wake_guard_t *g, uint8_t key, mbox_key_ev_t ev, int64_t now_ms);
bool mbox_wake_guard_armed(const mbox_wake_guard_t *g);
