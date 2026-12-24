// main/mbox_wake.c
#include "mbox_wake.h"

enum {
    WAKE_NONE = 0,
    WAKE_DOWN,
    WAKE_AFTER_RELEASE,
    WAKE_LONG_HELD,
};

void mbox_wake_guard_init(mbox_wake_guard_t *g)
{
    if (!g) return;
    g->state = WAKE_NONE;
    g->key = 0;
    g->until_ms = 0;
}

bool mbox_wake_guard_armed(const mbox_wake_guard_t *g)
{
    return g && g->state != WAKE_NONE;
}

void mbox_wake_guard_arm(mbox_wake_guard_t *g, uint8_t key, int64_t now_ms)
{
    if (!g) return;
    g->state = WAKE_DOWN;
    g->key = key;
    g->until_ms = now_ms + MBOX_WAKE_LONG_TIMEOUT_MS;
}

bool mbox_wake_guard_filter(mbox_wake_guard_t *g, uint8_t key, mbox_key_ev_t ev, int64_t now_ms)
{
    (void)key; // 三键语义相同:任意键的整串事件都吞掉,不区分唤醒键
    if (!g || g->state == WAKE_NONE) return false;

    if (now_ms >= g->until_ms) {
        // 兜底:等不到 CLICK/RELEASE 也撤防,并正常处理这次事件。
        g->state = WAKE_NONE;
        return false;
    }

    switch (g->state) {
    case WAKE_DOWN:
        if (ev == MBOX_KEY_EV_RELEASE) {
            g->state = WAKE_AFTER_RELEASE;
            g->until_ms = now_ms + MBOX_WAKE_CLICK_TIMEOUT_MS;
        } else if (ev == MBOX_KEY_EV_LONG) {
            g->state = WAKE_LONG_HELD;
        }
        return true; // 唤醒按下的整段过程都吞掉

    case WAKE_AFTER_RELEASE:
        if (ev == MBOX_KEY_EV_PRESS) {
            // 用户在 CLICK 判定窗口内又按了一次:这是新操作,放行。
            g->state = WAKE_NONE;
            return false;
        }
        if (ev == MBOX_KEY_EV_CLICK) {
            g->state = WAKE_NONE;
        }
        return true;

    case WAKE_LONG_HELD:
        if (ev == MBOX_KEY_EV_RELEASE) {
            g->state = WAKE_NONE;
        }
        return true;

    default:
        g->state = WAKE_NONE;
        return false;
    }
}
