// tests/test_mbox_snow.c —— 雪花模拟(玻璃罩内、确定性、风力响应)。
#include <stdio.h>

#include "mbox_snow.h"

#define CHECK(cond)                                                                  \
    do {                                                                             \
        if (!(cond)) {                                                               \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            return 1;                                                                \
        }                                                                            \
    } while (0)

static int all_inside(const mbox_snow_t *s)
{
    for (int i = 0; i < MBOX_SNOW_FLAKES; ++i) {
        if (!mbox_snow_inside(s->flakes[i].x_q8, s->flakes[i].y_q8)) {
            fprintf(stderr, "flake %d escaped at %d,%d\n", i, s->flakes[i].x_q8,
                    s->flakes[i].y_q8);
            return 0;
        }
    }
    return 1;
}

int main(void)
{
    mbox_snow_t a, b;
    mbox_snow_init(&a, 0x12345678u);
    mbox_snow_init(&b, 0x12345678u);

    for (int i = 0; i < MBOX_SNOW_FLAKES; ++i) {
        CHECK(a.flakes[i].size >= 2 && a.flakes[i].size <= 4);
        CHECK(a.flakes[i].vy_q8 > 0);
        // 尺寸只用于绘制,2..4 -> 像素 3..5(UI 用 size+1)。
        CHECK(a.flakes[i].size + 1 >= 3 && a.flakes[i].size + 1 <= 5);
    }
    CHECK(all_inside(&a));
    // 同种子确定性:两份状态完全一致。
    for (int i = 0; i < MBOX_SNOW_FLAKES; ++i) {
        CHECK(a.flakes[i].x_q8 == b.flakes[i].x_q8);
        CHECK(a.flakes[i].y_q8 == b.flakes[i].y_q8);
        CHECK(a.flakes[i].phase == b.flakes[i].phase);
        CHECK(a.flakes[i].vy_q8 == b.flakes[i].vy_q8);
    }

    // dt=0 不推进。
    mbox_snow_update(&a, 0, 0, 0);
    CHECK(a.flakes[0].y_q8 == b.flakes[0].y_q8);

    // 无风下落 10 s:始终在罩内,且有明显位移。
    const int32_t y0 = a.flakes[0].y_q8;
    for (int t = 0; t < 625; ++t) {
        mbox_snow_update(&a, 16, 0, 0);
        if (!all_inside(&a)) return 1;
    }
    CHECK(a.flakes[0].y_q8 != y0);

    // 确定性仍成立(同样驱动序列 → 同样结果)。
    for (int t = 0; t < 625; ++t) mbox_snow_update(&b, 16, 0, 0);
    for (int i = 0; i < MBOX_SNOW_FLAKES; ++i) {
        CHECK(a.flakes[i].x_q8 == b.flakes[i].x_q8);
        CHECK(a.flakes[i].y_q8 == b.flakes[i].y_q8);
    }

    // 轻摇 / 倾斜风力:右风让平均 x 比左风更大。
    mbox_snow_t wxr, wxl;
    mbox_snow_init(&wxr, 42);
    mbox_snow_init(&wxl, 42);
    for (int t = 0; t < 100; ++t) {
        mbox_snow_update(&wxr, 25, 200, 0);
        mbox_snow_update(&wxl, 25, -200, 0);
        if (!all_inside(&wxr) || !all_inside(&wxl)) return 1;
    }
    int64_t sum_r = 0, sum_l = 0;
    for (int i = 0; i < MBOX_SNOW_FLAKES; ++i) {
        sum_r += wxr.flakes[i].x_q8;
        sum_l += wxl.flakes[i].x_q8;
    }
    CHECK(sum_r > sum_l);

    // 纵向风(y>0 = 向下)叠加下落速度,不越界。
    mbox_snow_t down;
    mbox_snow_init(&down, 777);
    for (int t = 0; t < 200; ++t) {
        mbox_snow_update(&down, 16, 0, 256);
        if (!all_inside(&down)) return 1;
    }

    // 超大风力被内部钳制到 ±256,仍安全。
    mbox_snow_t gale;
    mbox_snow_init(&gale, 99);
    for (int t = 0; t < 200; ++t) {
        mbox_snow_update(&gale, 33, 32767, -32768);
        if (!all_inside(&gale)) return 1;
    }

    // dt 超长(clamp 100 ms)不越界。
    mbox_snow_t big;
    mbox_snow_init(&big, 5);
    mbox_snow_update(&big, 10000, 0, 0);
    CHECK(all_inside(&big));

    // Q8 → 像素四舍五入。
    CHECK(mbox_snow_px(0) == 0);
    CHECK(mbox_snow_px(127) == 0);
    CHECK(mbox_snow_px(128) == 1);
    CHECK(mbox_snow_px(383) == 1);
    CHECK(mbox_snow_px(384) == 2);
    CHECK(mbox_snow_px(68 * 256) == 68);

    // 罩内判定。
    CHECK(mbox_snow_inside(MBOX_SNOW_CENTER * 256, MBOX_SNOW_CENTER * 256));
    CHECK(mbox_snow_inside((MBOX_SNOW_CENTER + MBOX_SNOW_RADIUS) * 256, MBOX_SNOW_CENTER * 256));
    CHECK(!mbox_snow_inside((MBOX_SNOW_CENTER + MBOX_SNOW_RADIUS + 1) * 256,
                            MBOX_SNOW_CENTER * 256));
    CHECK(!mbox_snow_inside(MBOX_SNOW_CENTER * 256, -1));

    // 空指针防御。
    mbox_snow_init(NULL, 1);
    mbox_snow_update(NULL, 16, 100, 100);
    CHECK(mbox_snow_px(128) == 1);

    printf("test_mbox_snow: PASS\n");
    return 0;
}
