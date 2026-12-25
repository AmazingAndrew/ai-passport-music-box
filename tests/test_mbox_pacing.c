// tests/test_mbox_pacing.c —— 帧节拍休眠计算：正常帧、边界帧、超帧重置。
#include <assert.h>
#include <stdio.h>

#include "mbox_pacing.h"

int main(void)
{
    // 正常帧：只补足剩余周期。
    assert(mbox_pacing_sleep_ms(100u, 0u) == 100u);
    assert(mbox_pacing_sleep_ms(100u, 40u) == 60u);
    assert(mbox_pacing_sleep_ms(100u, 99u) == 1u);

    // 超帧：完整休眠一个周期，避免连续追帧饿死 IDLE。
    assert(mbox_pacing_sleep_ms(100u, 100u) == 100u);
    assert(mbox_pacing_sleep_ms(100u, 250u) == 100u);

    // 边界与非法周期：休眠至少 1 ms。
    assert(mbox_pacing_sleep_ms(1u, 0u) == 1u);
    assert(mbox_pacing_sleep_ms(1u, 1u) == 1u);
    assert(mbox_pacing_sleep_ms(0u, 0u) == 1u);
    assert(mbox_pacing_sleep_ms(0u, 25u) == 1u);

    puts("MBox frame pacing tests: PASS");
    return 0;
}
