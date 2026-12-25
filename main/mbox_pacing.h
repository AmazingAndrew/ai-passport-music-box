// main/mbox_pacing.h
// 帧节拍计算:把"一帧工作耗时"换算成这一轮应休眠的毫秒数。
// 纯逻辑、无 FreeRTOS 依赖，便于在 host 测试里验证超帧/边界行为。
#pragma once

#include <stdint.h>

// 计算固定帧周期下的休眠时长。
//
// 参数:
//   period_ms  目标帧周期（毫秒，必须 > 0；为 0 时按 1 ms 处理）。
//   work_ms    本轮从帧起点到进入休眠前实际经过的毫秒数。
// 返回:
//   传给 vTaskDelay 的毫秒数，始终 >= 1。
//
// 语义:
//   * 未超帧（work_ms < period_ms）：只补足剩余周期，维持目标帧率；
//   * 已超帧（work_ms >= period_ms）：不再"追赶"欠下的帧（否则 vTaskDelayUntil
//     会在落后时立即返回，主循环连续空转并把 IDLE 饿死），而是完整休眠一个
//     周期，重置相位并把 CPU 交还给 IDLE 任务喂狗。
static inline uint32_t mbox_pacing_sleep_ms(uint32_t period_ms, uint32_t work_ms)
{
    if (period_ms == 0u) return 1u;
    if (work_ms >= period_ms) return period_ms;
    return period_ms - work_ms;
}
