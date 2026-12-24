// main/mbox_wind.c —— 上发条棘轮音效,整数定点实现(参考 WinterAudio::wind)。
#include "mbox_wind.h"

#include <string.h>

#define WIND_TURN_SAMPLES 7680u
#define WIND_TICK_STEP 640u
#define WIND_LATCH_AT 7040u
#define WIND_TAIL_SAMPLES 1600u // 100 ms 余振
#define WIND_PENDING_MAX 4u

// 系数(Q15):0.974 棘轮包络衰减;1.51 / -0.917 金属谐振器。
#define RATCHET_DECAY_Q15 31916
#define RING_A_Q15 49480
#define RING_B_Q15 30048

static int32_t wind_noise(mbox_wind_t *w)
{
    // 与 WinterAudio::noise() 相同的 xorshift32,输出 Q15 [-32768, 32767]。
    w->rng ^= w->rng << 13;
    w->rng ^= w->rng >> 17;
    w->rng ^= w->rng << 5;
    return (int32_t)(w->rng >> 16) - 32768;
}

void mbox_wind_init(mbox_wind_t *w)
{
    if (!w) return;
    memset(w, 0, sizeof(*w));
    w->rng = 23487931u; // 参考实现的初始种子
}

void mbox_wind_trigger(mbox_wind_t *w)
{
    if (!w) return;
    if (!w->active) {
        w->active = true;
        w->wind_sample = 0;
        w->pending = 1;
        w->tail = 0;
        w->ratchet = 0;
        w->metal = 0;
        w->metal_old = 0;
        return;
    }
    if (w->pending < WIND_PENDING_MAX) w->pending++;
}

bool mbox_wind_active(const mbox_wind_t *w)
{
    return w && w->active;
}

void mbox_wind_render(mbox_wind_t *w, int16_t *pcm, uint32_t frames)
{
    if (!w || !pcm || !w->active) return;

    for (uint32_t i = 0; i < frames; ++i) {
        if (w->pending > 0) {
            if (w->wind_sample % WIND_TICK_STEP == 0) {
                if (w->wind_sample == WIND_LATCH_AT) {
                    // 最后的落锁齿略重(参考 0.24)。
                    w->ratchet = 7864;
                } else {
                    // 0.123 + 0.036*noise。
                    const int32_t n = wind_noise(w);
                    w->ratchet = 4030 + (int32_t)(((int64_t)n * 1180) >> 15);
                }
            }
            if (++w->wind_sample >= WIND_TURN_SAMPLES) {
                w->wind_sample = 0;
                w->pending--;
                if (w->pending == 0) w->tail = WIND_TAIL_SAMPLES;
            }
        } else if (w->tail > 0) {
            --w->tail;
        } else {
            w->active = false;
            w->ratchet = 0;
            w->metal = 0;
            w->metal_old = 0;
            break;
        }

        const int32_t impulse = (int32_t)(((int64_t)w->ratchet * wind_noise(w)) >> 15);
        w->ratchet = (int32_t)(((int64_t)w->ratchet * RATCHET_DECAY_Q15) >> 15);
        int32_t ring = (int32_t)(((int64_t)RING_A_Q15 * w->metal -
                                  (int64_t)RING_B_Q15 * w->metal_old) >> 15) +
                       impulse;
        if (ring > 24000) ring = 24000;
        if (ring < -24000) ring = -24000;
        w->metal_old = w->metal;
        w->metal = ring;
        // 参考混音:impulse*0.8 + ring*0.35。
        const int32_t wind = (impulse * 4) / 5 + (ring * 35) / 100;

        int32_t mixed = (int32_t)pcm[i] + wind;
        if (mixed > 32767) mixed = 32767;
        if (mixed < -32768) mixed = -32768;
        pcm[i] = (int16_t)mixed;
    }
}
