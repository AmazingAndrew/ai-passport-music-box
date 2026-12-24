// tests/test_mbox_session.c —— 会话层纯逻辑:省电策略、电量节奏、NVS 曲目迁移。
#include <stdio.h>

#include "mbox_session.h"

#define CHECK(cond)                                                                  \
    do {                                                                             \
        if (!(cond)) {                                                               \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            return 1;                                                                \
        }                                                                            \
    } while (0)

int main(void)
{
    // 播放中 = 持续活动:即使很久无按键/无倾斜也不调暗、不息屏。
    CHECK(mbox_session_screen_step(MBOX_ST_PLAYING, 0, false) == MBOX_SCREEN_KEEP);
    CHECK(mbox_session_screen_step(MBOX_ST_PLAYING, 45000, false) == MBOX_SCREEN_KEEP);
    CHECK(mbox_session_screen_step(MBOX_ST_PLAYING, 120000, false) == MBOX_SCREEN_KEEP);
    CHECK(mbox_session_screen_step(MBOX_ST_PLAYING, 500000, true) == MBOX_SCREEN_KEEP);

    // 待机:45 s 调暗一次,120 s 息屏停音。
    CHECK(mbox_session_screen_step(MBOX_ST_IDLE, 0, false) == MBOX_SCREEN_KEEP);
    CHECK(mbox_session_screen_step(MBOX_ST_IDLE, 44999, false) == MBOX_SCREEN_KEEP);
    CHECK(mbox_session_screen_step(MBOX_ST_IDLE, 45000, false) == MBOX_SCREEN_DIM);
    CHECK(mbox_session_screen_step(MBOX_ST_IDLE, 45000, true) == MBOX_SCREEN_KEEP);
    CHECK(mbox_session_screen_step(MBOX_ST_IDLE, 119999, true) == MBOX_SCREEN_KEEP);
    CHECK(mbox_session_screen_step(MBOX_ST_IDLE, 120000, false) == MBOX_SCREEN_OFF_STOP);
    CHECK(mbox_session_screen_step(MBOX_ST_IDLE, 120000, true) == MBOX_SCREEN_OFF_STOP);

    // 暂停:45 s 调暗,120 s 息屏但保留暂停恢复点(不是 STOP)。
    CHECK(mbox_session_screen_step(MBOX_ST_PAUSED, 0, false) == MBOX_SCREEN_KEEP);
    CHECK(mbox_session_screen_step(MBOX_ST_PAUSED, 44999, false) == MBOX_SCREEN_KEEP);
    CHECK(mbox_session_screen_step(MBOX_ST_PAUSED, 45000, false) == MBOX_SCREEN_DIM);
    CHECK(mbox_session_screen_step(MBOX_ST_PAUSED, 45000, true) == MBOX_SCREEN_KEEP);
    CHECK(mbox_session_screen_step(MBOX_ST_PAUSED, 119999, true) == MBOX_SCREEN_KEEP);
    CHECK(mbox_session_screen_step(MBOX_ST_PAUSED, 120000, false) == MBOX_SCREEN_OFF_HOLD);
    CHECK(mbox_session_screen_step(MBOX_ST_PAUSED, 120000, true) == MBOX_SCREEN_OFF_HOLD);
    CHECK(mbox_session_screen_step(MBOX_ST_PAUSED, 999999, true) == MBOX_SCREEN_OFF_HOLD);

    // 电量轮询:亮屏 2 s,息屏 10 s。
    CHECK(mbox_session_battery_interval_ms(true) == 2000u);
    CHECK(mbox_session_battery_interval_ms(false) == 10000u);

    // NVS v4(当前 6 首):0..5 原样;越界回落 0。
    for (uint8_t i = 0; i < 6; ++i) {
        CHECK(mbox_session_map_song(MBOX_NVS_VER, i, 6) == i);
    }
    CHECK(mbox_session_map_song(MBOX_NVS_VER, 6, 6) == 0);
    CHECK(mbox_session_map_song(MBOX_NVS_VER, 255, 6) == 0);

    // NVS v3(8 首):移除 1(Jingle Bells)与 5(Canon in D)→ 0;
    // 旧 2/3/4/6/7 → 新 1/2/3/4/5。
    {
        const uint8_t map[9] = { 0, 0, 1, 2, 3, 0, 4, 5, 0 };
        for (uint8_t i = 0; i < 9; ++i) {
            CHECK(mbox_session_map_song(3, i, 6) == map[i]);
        }
        CHECK(mbox_session_map_song(3, 255, 6) == 0);
    }

    // NVS v1/v2(9 首):先移除 6(Fur Elise)并前移,再套用 v3 → v4 映射。
    // 旧 1/5/6/9 → 0;旧 2/3/4 → 新 1/2/3;旧 7/8 → 新 4/5。
    for (uint8_t ver = 1; ver <= 2; ++ver) {
        const uint8_t map[10] = { 0, 0, 1, 2, 3, 0, 0, 4, 5, 0 };
        for (uint8_t i = 0; i < 10; ++i) {
            CHECK(mbox_session_map_song(ver, i, 6) == map[i]);
        }
    }
    CHECK(mbox_session_map_song(3, 0, 0) == 0);

    printf("test_mbox_session: PASS\n");
    return 0;
}
