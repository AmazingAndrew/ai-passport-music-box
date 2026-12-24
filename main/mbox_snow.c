// main/mbox_snow.c
#include "mbox_snow.h"

#include <string.h>

#define WIND_MAX_PX_S 55
#define WIND_Y_MAX_PX_S 12
#define SWAY_STEP_Q8 96
#define MAX_DT_MS 100u

static uint32_t rng_next(uint32_t *state)
{
    uint32_t x = *state;
    if (x == 0) x = 0x2545F491u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

int mbox_snow_px(int32_t q8)
{
    return (int)((q8 + 128) >> 8);
}

bool mbox_snow_inside(int32_t x_q8, int32_t y_q8)
{
    const int64_t dx = (int64_t)x_q8 - (int64_t)MBOX_SNOW_CENTER * 256;
    const int64_t dy = (int64_t)y_q8 - (int64_t)MBOX_SNOW_CENTER * 256;
    const int64_t r = (int64_t)MBOX_SNOW_RADIUS * 256;
    return dx * dx + dy * dy <= r * r && y_q8 >= 0;
}

static void flake_respawn(mbox_flake_t *f, uint32_t *rng)
{
    // 从玻璃罩内顶部重新落入:y = 11..18 px,按该高度弦宽取 x。
    const int y = 11 + (int)(rng_next(rng) % 8u);
    f->y_q8 = y * 256 + (int32_t)(rng_next(rng) & 0xFFu);
    const int span = 52; // ±26 px,在 y>=11 的弦宽内(弦半宽约 32..38 px)
    f->x_q8 = (MBOX_SNOW_CENTER - span / 2 + (int)(rng_next(rng) % (uint32_t)span)) * 256;
    f->phase = (uint8_t)(rng_next(rng) & 63u);
    f->vy_q8 = (int16_t)(2800 + (int32_t)f->size * 650);
}

void mbox_snow_init(mbox_snow_t *s, uint32_t seed)
{
    if (!s) return;
    memset(s, 0, sizeof(*s));
    s->rng = seed ? seed : 0x9E3779B9u;
    for (int i = 0; i < MBOX_SNOW_FLAKES; ++i) {
        mbox_flake_t *f = &s->flakes[i];
        f->size = (uint8_t)(2 + (int)(rng_next(&s->rng) % 3u));
        f->phase = (uint8_t)(rng_next(&s->rng) & 63u);
        f->vy_q8 = (int16_t)(2800 + (int32_t)f->size * 650);
        // 拒绝采样,保证初始位置都在玻璃罩内。
        for (int t = 0; t < 64; ++t) {
            const int x = 6 + (int)(rng_next(&s->rng) % (MBOX_SNOW_SPACE - 12));
            const int y = 6 + (int)(rng_next(&s->rng) % (MBOX_SNOW_SPACE - 12));
            f->x_q8 = x * 256 + (int32_t)(rng_next(&s->rng) & 0xFFu);
            f->y_q8 = y * 256 + (int32_t)(rng_next(&s->rng) & 0xFFu);
            if (mbox_snow_inside(f->x_q8, f->y_q8)) break;
        }
    }
}

void mbox_snow_update(mbox_snow_t *s, uint32_t dt_ms, int16_t wind_x, int16_t wind_y)
{
    if (!s) return;
    if (dt_ms == 0) return;
    if (dt_ms > MAX_DT_MS) dt_ms = MAX_DT_MS;

    if (wind_x < -256) wind_x = -256;
    if (wind_x > 256) wind_x = 256;
    if (wind_y < -256) wind_y = -256;
    if (wind_y > 256) wind_y = 256;

    const int32_t wind_vx_q8 = (int32_t)wind_x * WIND_MAX_PX_S; // Q8 px/s
    const int32_t wind_vy_q8 = (int32_t)wind_y * WIND_Y_MAX_PX_S;

    for (int i = 0; i < MBOX_SNOW_FLAKES; ++i) {
        mbox_flake_t *f = &s->flakes[i];
        f->phase = (uint8_t)((f->phase + 1u) & 63u);
        const int32_t tri = f->phase < 32u ? (int32_t)f->phase : 63 - (int32_t)f->phase; // 0..31
        const int32_t sway_q8 = (tri - 16) * SWAY_STEP_Q8;

        int32_t vy_q8 = (int32_t)f->vy_q8 + wind_vy_q8;
        if (vy_q8 < 512) vy_q8 = 512; // 至少 2 px/s,避免悬停不动

        f->x_q8 += ((wind_vx_q8 + sway_q8) * (int32_t)dt_ms) / 1000;
        f->y_q8 += (vy_q8 * (int32_t)dt_ms) / 1000;

        if (!mbox_snow_inside(f->x_q8, f->y_q8)) {
            flake_respawn(f, &s->rng);
        }
    }
}
