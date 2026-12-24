// main/mbox_session.h
// 会话层的纯逻辑:省电策略、电量轮询节奏、NVS 曲目迁移。可在 host 上单测。
//
// 交互约束:
//   * 播放中视作持续活动:不调暗、不息屏(S1:机器在响,屏幕需要继续展示动画)。
//   * 暂停中:45 s 调暗;120 s 息屏但保留暂停状态与 player 位置,音频任务挂起、
//     codec 休眠;唤醒后仍在暂停页,再按 OK 从原位置续播,不丢恢复点。
//   * 待机:沿用 45 s 调暗 / 120 s 息屏停音(回归 IDLE)。
//   * 电量轮询:亮屏 2 s 一次,息屏降到 10 s 一次;唤醒立即补读一次。
//   * NVS:v1/v2 为 9 首曲库,v3 为 8 首(移除第 6 首 Fur Elise),
//     v4 为 6 首(移除 Jingle Bells 与 Canon in D);逐版本迁移旧索引,
//     已删除曲目回落 0,越界回落 0。
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "mbox_control.h"
#include "mbox_power.h"

#define MBOX_NVS_VER 4u
#define MBOX_NVS_V3_VER 3u
#define MBOX_LEGACY_SONG_COUNT 9u
#define MBOX_V3_SONG_COUNT 8u
#define MBOX_BATT_POLL_ON_MS 2000u
#define MBOX_BATT_POLL_OFF_MS 10000u

typedef enum {
    MBOX_SCREEN_KEEP = 0,
    MBOX_SCREEN_DIM,
    MBOX_SCREEN_OFF_STOP, // 待机息屏:停机、清状态
    MBOX_SCREEN_OFF_HOLD, // 暂停息屏:保留暂停状态与播放器位置
} mbox_screen_step_t;

static inline mbox_screen_step_t mbox_session_screen_step(uint8_t state, int64_t idle_ms,
                                                          bool dimmed)
{
    if (state == MBOX_ST_PLAYING) return MBOX_SCREEN_KEEP; // 播放即活动
    if (idle_ms >= MBOX_POWER_OFF_AFTER_MS) {
        return state == MBOX_ST_PAUSED ? MBOX_SCREEN_OFF_HOLD : MBOX_SCREEN_OFF_STOP;
    }
    if (idle_ms >= MBOX_POWER_DIM_AFTER_MS && !dimmed) return MBOX_SCREEN_DIM;
    return MBOX_SCREEN_KEEP;
}

static inline uint32_t mbox_session_battery_interval_ms(bool screen_on)
{
    return screen_on ? MBOX_BATT_POLL_ON_MS : MBOX_BATT_POLL_OFF_MS;
}

static inline uint8_t mbox_session_map_song(uint8_t ver, uint8_t saved, uint8_t count)
{
    if (count == 0) return 0;
    uint8_t idx = saved;
    if (ver < MBOX_NVS_V3_VER) {
        // v1/v2 曲库 9 首;第 6 首(Fur Elise)移除,后面的曲目前移一位。
        if (idx == 6u) idx = 0u;
        else if (idx > 6u) idx = (uint8_t)(idx - 1u);
    }
    if (ver < MBOX_NVS_VER) {
        // v3 曲库 8 首:移除 1(Jingle Bells)与 5(Canon in D),
        // 原 0/2/3/4/6/7 依次映射到新曲库的 0/1/2/3/4/5。
        static const uint8_t v3_to_v4[8] = { 0, 0, 1, 2, 3, 0, 4, 5 };
        idx = idx < 8u ? v3_to_v4[idx] : 0u;
    }
    return idx < count ? idx : 0u;
}
