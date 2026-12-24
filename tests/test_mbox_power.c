// tests/test_mbox_power.c —— 分级空闲省电的阈值与一次性调暗语义。
#include <stdio.h>

#include "mbox_power.h"

#define CHECK(cond)                                                                  \
    do {                                                                             \
        if (!(cond)) {                                                               \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            return 1;                                                                \
        }                                                                            \
    } while (0)

int main(void)
{
    CHECK(MBOX_POWER_DIM_AFTER_MS == 45000);
    CHECK(MBOX_POWER_OFF_AFTER_MS == 120000);
    CHECK(MBOX_POWER_BRIGHT_DIM < MBOX_POWER_BRIGHT_NORMAL);

    CHECK(mbox_power_step(0, false) == MBOX_POWER_KEEP);
    CHECK(mbox_power_step(44999, false) == MBOX_POWER_KEEP);
    CHECK(mbox_power_step(45000, false) == MBOX_POWER_DIM);
    // 调暗只发生一次(已经 dimmed 后不再重复下发)。
    CHECK(mbox_power_step(45000, true) == MBOX_POWER_KEEP);
    CHECK(mbox_power_step(60000, true) == MBOX_POWER_KEEP);
    CHECK(mbox_power_step(119999, true) == MBOX_POWER_KEEP);
    CHECK(mbox_power_step(120000, false) == MBOX_POWER_OFF);
    CHECK(mbox_power_step(120000, true) == MBOX_POWER_OFF);
    CHECK(mbox_power_step(500000, true) == MBOX_POWER_OFF);

    printf("test_mbox_power: PASS\n");
    return 0;
}
