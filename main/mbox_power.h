// main/mbox_power.h
// 分级空闲省电的纯逻辑(可 host 测试):空闲计时 → 保持 / 调暗 / 息屏。
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define MBOX_POWER_DIM_AFTER_MS 45000
#define MBOX_POWER_OFF_AFTER_MS 120000
#define MBOX_POWER_BRIGHT_NORMAL 65
#define MBOX_POWER_BRIGHT_DIM 20

typedef enum {
    MBOX_POWER_KEEP = 0,
    MBOX_POWER_DIM, // 本 tick 应把背光降到调暗档(只降一次)
    MBOX_POWER_OFF, // 本 tick 应息屏并停音
} mbox_power_step_t;

static inline mbox_power_step_t mbox_power_step(int64_t idle_ms, bool dimmed)
{
    if (idle_ms >= MBOX_POWER_OFF_AFTER_MS) return MBOX_POWER_OFF;
    if (idle_ms >= MBOX_POWER_DIM_AFTER_MS && !dimmed) return MBOX_POWER_DIM;
    return MBOX_POWER_KEEP;
}
