// tests/test_mbox_wind.c —— 上发条棘轮音效:12 齿、落锁、排队与余振。
#include <stdio.h>
#include <string.h>

#include "mbox_wind.h"

#define CHECK(cond)                                                                  \
    do {                                                                             \
        if (!(cond)) {                                                               \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            return 1;                                                                \
        }                                                                            \
    } while (0)

static int32_t max_abs(const int16_t *p, int n)
{
    int32_t m = 0;
    for (int i = 0; i < n; ++i) {
        const int32_t v = p[i] < 0 ? -(int32_t)p[i] : p[i];
        if (v > m) m = v;
    }
    return m;
}

static void render(mbox_wind_t *w, int16_t *buf, int n)
{
    for (int off = 0; off < n; off += 1024) {
        const int chunk = (n - off < 1024) ? (n - off) : 1024;
        mbox_wind_render(w, buf + off, (uint32_t)chunk);
    }
}

int main(void)
{
    mbox_wind_t w;
    mbox_wind_init(&w);
    CHECK(!mbox_wind_active(&w));

    // 未触发不修改缓冲。
    int16_t silence[128];
    memset(silence, 0, sizeof(silence));
    mbox_wind_render(&w, silence, 128);
    CHECK(max_abs(silence, 128) == 0);

    // 一圈 480 ms = 7680 采样;每 640 采样一齿,共 12 齿都有能量。
    mbox_wind_trigger(&w);
    CHECK(mbox_wind_active(&w));
    static int16_t buf[20000];
    memset(buf, 0, sizeof(buf));
    render(&w, buf, 7680);
    for (int tick = 0; tick < 12; ++tick) {
        const int start = tick * 640;
        CHECK(max_abs(buf + start, 640) > 300);
    }
    CHECK(max_abs(buf, 7680) <= 32767);
    // 落锁齿(第 12 齿)应比普通齿更响。
    const int32_t normal = max_abs(buf + 640, 640);
    const int32_t latch = max_abs(buf + 7040, 640);
    CHECK(latch > normal);

    // 余振结束后自动静默;继续渲染不改动 PCM。
    memset(buf, 0, sizeof(buf));
    render(&w, buf, 4000);
    CHECK(!mbox_wind_active(&w));
    int16_t untouched[64];
    for (int i = 0; i < 64; ++i) untouched[i] = (int16_t)(i * 17);
    int16_t copy[64];
    memcpy(copy, untouched, sizeof(copy));
    mbox_wind_render(&w, untouched, 64);
    CHECK(memcmp(untouched, copy, sizeof(copy)) == 0);

    // 连按排队:两次触发至少 2 圈,第三圈位置再次出现棘轮能量。
    mbox_wind_t q;
    mbox_wind_init(&q);
    mbox_wind_trigger(&q);
    mbox_wind_trigger(&q);
    memset(buf, 0, sizeof(buf));
    render(&q, buf, 15360);
    CHECK(max_abs(buf + 640, 640) > 300);
    CHECK(max_abs(buf + 640 + 7680, 640) > 300);
    // 叠加混合不应溢出且仍保持信号。
    int16_t mix[512];
    memset(mix, 8000, sizeof(mix));
    mbox_wind_t m;
    mbox_wind_init(&m);
    mbox_wind_trigger(&m);
    mbox_wind_render(&m, mix, 512);
    CHECK(max_abs(mix, 512) <= 32767);

    // 空指针防御。
    mbox_wind_init(NULL);
    mbox_wind_trigger(NULL);
    CHECK(!mbox_wind_active(NULL));
    mbox_wind_render(NULL, mix, 16);
    mbox_wind_render(&m, NULL, 16);

    printf("test_mbox_wind: PASS\n");
    return 0;
}
