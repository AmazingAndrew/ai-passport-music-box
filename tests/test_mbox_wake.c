// tests/test_mbox_wake.c —— 息屏唤醒按键守卫:点亮屏幕的那一次按键必须被完整消费。
#include <stdio.h>

#include "mbox_wake.h"

#define CHECK(cond)                                                                  \
    do {                                                                             \
        if (!(cond)) {                                                               \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            return 1;                                                                \
        }                                                                            \
    } while (0)

#define KEY_OK 1u
#define KEY_UP 0u

int main(void)
{
    mbox_wake_guard_t g;
    mbox_wake_guard_init(&g);
    CHECK(!mbox_wake_guard_armed(&g));
    // 未武装时一律放行。
    CHECK(!mbox_wake_guard_filter(&g, KEY_OK, MBOX_KEY_EV_CLICK, 1000));

    // --- 短按唤醒:PRESS -> RELEASE -> CLICK 整串吞掉,CLICK 后撤防 ---
    mbox_wake_guard_arm(&g, KEY_OK, 1000);
    CHECK(mbox_wake_guard_armed(&g));
    CHECK(mbox_wake_guard_filter(&g, KEY_OK, MBOX_KEY_EV_PRESS, 1010));
    CHECK(mbox_wake_guard_filter(&g, KEY_OK, MBOX_KEY_EV_RELEASE, 1120));
    CHECK(mbox_wake_guard_armed(&g)); // 还在等 CLICK
    CHECK(mbox_wake_guard_filter(&g, KEY_OK, MBOX_KEY_EV_CLICK, 1300));
    CHECK(!mbox_wake_guard_armed(&g));
    // 下一次真实点击正常派发。
    CHECK(!mbox_wake_guard_filter(&g, KEY_OK, MBOX_KEY_EV_PRESS, 2000));
    CHECK(!mbox_wake_guard_filter(&g, KEY_OK, MBOX_KEY_EV_CLICK, 2120));

    // --- 长按唤醒:PRESS -> LONG -> RELEASE 全吞,RELEASE 后撤防 ---
    mbox_wake_guard_arm(&g, KEY_OK, 3000);
    CHECK(mbox_wake_guard_filter(&g, KEY_OK, MBOX_KEY_EV_PRESS, 3010));
    CHECK(mbox_wake_guard_filter(&g, KEY_OK, MBOX_KEY_EV_LONG, 3520));
    CHECK(mbox_wake_guard_armed(&g)); // 长按还按着,继续吞
    CHECK(mbox_wake_guard_filter(&g, KEY_OK, MBOX_KEY_EV_RELEASE, 3900));
    CHECK(!mbox_wake_guard_armed(&g));
    CHECK(!mbox_wake_guard_filter(&g, KEY_OK, MBOX_KEY_EV_PRESS, 4000));

    // --- 超时兜底:一直等不到 CLICK/RELEASE,到期后的事件正常派发 ---
    mbox_wake_guard_arm(&g, KEY_OK, 5000);
    CHECK(mbox_wake_guard_filter(&g, KEY_OK, MBOX_KEY_EV_PRESS, 5010));
    CHECK(!mbox_wake_guard_filter(&g, KEY_OK, MBOX_KEY_EV_CLICK,
                                  5010 + MBOX_WAKE_LONG_TIMEOUT_MS + 1));
    CHECK(!mbox_wake_guard_armed(&g));

    // --- 等到 CLICK 的窗口超时(450 ms) ---
    mbox_wake_guard_arm(&g, KEY_OK, 9000);
    CHECK(mbox_wake_guard_filter(&g, KEY_OK, MBOX_KEY_EV_PRESS, 9001));
    CHECK(mbox_wake_guard_filter(&g, KEY_OK, MBOX_KEY_EV_RELEASE, 9050));
    const int64_t after = 9050 + MBOX_WAKE_CLICK_TIMEOUT_MS + 1;
    CHECK(!mbox_wake_guard_filter(&g, KEY_OK, MBOX_KEY_EV_CLICK, after));
    CHECK(!mbox_wake_guard_armed(&g));

    // --- 双击:第二个 PRESS 在 CLICK 判定窗口内到达 → 视为新操作,放行 ---
    mbox_wake_guard_arm(&g, KEY_UP, 12000);
    CHECK(mbox_wake_guard_filter(&g, KEY_UP, MBOX_KEY_EV_PRESS, 12001));
    CHECK(mbox_wake_guard_filter(&g, KEY_UP, MBOX_KEY_EV_RELEASE, 12060));
    CHECK(!mbox_wake_guard_filter(&g, KEY_UP, MBOX_KEY_EV_PRESS, 12140));
    CHECK(!mbox_wake_guard_armed(&g));

    // --- 数字键/不同键也按同一套逻辑工作,状态不串 ---
    mbox_wake_guard_arm(&g, KEY_UP, 15000);
    CHECK(mbox_wake_guard_filter(&g, KEY_UP, MBOX_KEY_EV_PRESS, 15001));
    CHECK(mbox_wake_guard_filter(&g, KEY_UP, MBOX_KEY_EV_LONG, 15505));
    CHECK(mbox_wake_guard_filter(&g, KEY_UP, MBOX_KEY_EV_RELEASE, 15600));
    CHECK(!mbox_wake_guard_filter(&g, KEY_UP, MBOX_KEY_EV_CLICK, 15700));

    // 空指针防御。
    mbox_wake_guard_init(NULL);
    mbox_wake_guard_arm(NULL, KEY_OK, 0);
    CHECK(!mbox_wake_guard_filter(NULL, KEY_OK, MBOX_KEY_EV_PRESS, 0));
    CHECK(!mbox_wake_guard_armed(NULL));

    printf("test_mbox_wake: PASS\n");
    return 0;
}
