// tests/test_mbox_synth.c —— 八音盒合成器:三模态音色、衰减、时长、复音与压缩/限幅。
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "mbox_synth.h"
#include "mbox_tables.h"

#define CHECK(cond)                                                                  \
    do {                                                                             \
        if (!(cond)) {                                                               \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            return 1;                                                                \
        }                                                                            \
    } while (0)

#define RELEASE_SAMPLES MBOX_SYNTH_RELEASE_SAMPLES
#define OUTPUT_CAP MBOX_SYNTH_OUTPUT_CAP
#define REVERB_WINDOW MBOX_SYNTH_REVERB_WINDOW

static int16_t buf[20000];

// 单频幅度(直接 DFT,仅主机测试使用)。
static double tone_mag(const int16_t *x, int n, double freq)
{
    double re = 0.0, im = 0.0;
    const double w = 2.0 * 3.14159265358979323846 * freq / 16000.0;
    for (int i = 0; i < n; ++i) {
        const double t = w * (double)i;
        re += (double)x[i] * cos(t);
        im -= (double)x[i] * sin(t);
    }
    return sqrt(re * re + im * im) / (double)n;
}

// 从生成表里的 (A = 2*r*cos w, B = r^2) 反解模态频率比。
static double partial_ratio(int level, int midi, int p)
{
    const double r = sqrt((double)mbox_partial_b_q15[level][p] / 32768.0);
    const double cosw = ((double)mbox_partial_a_q15[level][midi][p] / 32768.0) / (2.0 * r);
    return acos(cosw) / (2.0 * 3.14159265358979323846);
}

int main(void)
{
    mbox_synth_t s;
    mbox_synth_init(&s);
    CHECK(!mbox_synth_active(&s));
    CHECK(!mbox_synth_ringing(&s));
    CHECK(mbox_synth_active_count(&s) == 0);

    // 空合成器输出全 0。
    mbox_synth_render(&s, buf, 512);
    for (int i = 0; i < 512; ++i) CHECK(buf[i] == 0);

    // --- 音色表:1.0 / 2.002 / 2.756 三个模态,高音屏蔽 tine 与 Nyquist 外的模态 ---
    {
        // 以 A4(69,440 Hz)为例反解频率(相对 Fs),近似比值 1 / 2.002 / 2.756。
        const double f0 = partial_ratio(MBOX_SYNTH_LEVEL_MELODY_SHORT, 69, 0) * 16000.0;
        const double f1 = partial_ratio(MBOX_SYNTH_LEVEL_MELODY_SHORT, 69, 1) * 16000.0;
        const double f2 = partial_ratio(MBOX_SYNTH_LEVEL_MELODY_SHORT, 69, 2) * 16000.0;
        CHECK(fabs(f0 - 440.0) < 3.0);
        CHECK(fabs(f1 / f0 - 2.002) < 0.002);
        CHECK(fabs(f2 / f0 - 2.756) < 0.004);
        // 低音 A4 三个模态都存在;>1600 Hz 时 tine 位关闭。
        CHECK((mbox_partial_mask[69] & 0x7u) == 0x7u);
        CHECK((mbox_partial_mask[90] & 0x4u) != 0); // midi 90≈1480 Hz <1600 → 有 tine
        CHECK((mbox_partial_mask[95] & 0x4u) == 0); // midi 95≈1975 Hz >1600 → 无 tine
        // 高音不被别名折返:所有启用的模态都低于 0.45*Fs = 7200 Hz。
        for (int m = 0; m < 128; ++m) {
            for (int p = 0; p < MBOX_SYNTH_PARTIALS; ++p) {
                if (mbox_partial_mask[m] & (1u << p)) {
                    CHECK(partial_ratio(MBOX_SYNTH_LEVEL_MELODY_SHORT, m, p) * 16000.0 < 7200.0);
                }
            }
        }
        // 七档衰减系数均有效:基频/泛音 B 随档位变化,而 tine 保持短衰减。
        for (int level = 0; level < MBOX_SYNTH_DECAY_LEVELS; ++level) {
            CHECK(mbox_partial_b_q15[level][0] > mbox_partial_b_q15[level][2]);
            CHECK(mbox_partial_b_q15[level][0] == mbox_partial_b_q15[level][1]);
        }
        CHECK(mbox_partial_b_q15[MBOX_SYNTH_LEVEL_MELODY_SHORT][0] <
              mbox_partial_b_q15[MBOX_SYNTH_LEVEL_MELODY_HOLD][0]);
        CHECK(mbox_partial_b_q15[MBOX_SYNTH_LEVEL_BASS_SHORT][0] <
              mbox_partial_b_q15[MBOX_SYNTH_LEVEL_BASS_LONG][0]);
    }

    // --- 单音:A4(69),gate=8000 采样 ---
    CHECK(!mbox_synth_note_on(&s, 200, 100)); // midi 超出 0..127
    CHECK(mbox_synth_note_on(&s, 69, 8000));
    CHECK(mbox_synth_active(&s));
    CHECK(mbox_synth_active_count(&s) == 1);

    int peak = 0;
    int prev = 0;
    int max_jump = 0;
    int last_nonzero = -1;
    int first = 0;
    const int total = 8000 + (int)RELEASE_SAMPLES + (int)REVERB_WINDOW + 512;
    int16_t tmp[256];
    int pos = 0;
    while (pos < total) {
        const int n = (total - pos) < (int)sizeof(tmp) / (int)sizeof(tmp[0])
                          ? (total - pos)
                          : (int)sizeof(tmp) / (int)sizeof(tmp[0]);
        mbox_synth_render(&s, tmp, (uint32_t)n);
        for (int j = 0; j < n; ++j) {
            const int v = tmp[j];
            if (pos == 0) first = v;
            CHECK(v >= -OUTPUT_CAP && v <= OUTPUT_CAP);
            const int mag = abs(v);
            if (mag > peak) peak = mag;
            if (mag != 0) last_nonzero = pos;
            const int jump = abs(v - prev);
            if (jump > max_jump) max_jump = jump;
            prev = v;
            pos++;
        }
    }
    // 4 ms 线性起音,没有一上来就满幅的爆音。
    CHECK(abs(first) <= 400);
    // 单音峰值适中(约 0.1~0.22 FS),不是旧实现那种顶到限幅上限的失真波形。
    CHECK(peak > 2500 && peak < 8000);
    // 相邻样本差受控(高次模态 + 短金属 tine,阈值保守)。
    CHECK(max_jump <= 5000);
    // 门限 8000 + 释放 96 后声部已结束,但还有混响尾巴。
    CHECK(!mbox_synth_active(&s));
    CHECK(last_nonzero > 8000 + (int)RELEASE_SAMPLES + 5);
    CHECK(last_nonzero <= 8000 + (int)RELEASE_SAMPLES + (int)REVERB_WINDOW + 32);
    // 尾音窗口结束后严格为 0。
    CHECK(!mbox_synth_ringing(&s));
    mbox_synth_render(&s, tmp, 64);
    for (int i = 0; i < 64; ++i) CHECK(tmp[i] == 0);

    // --- 衰减:音头明显高于 0.4 s 后;tine 在 60 ms 内快速衰减 ---
    mbox_synth_init(&s);
    CHECK(mbox_synth_note_on(&s, 69, 16000));
    for (int i = 0; i < 8000; ++i) mbox_synth_render(&s, buf + i, 1);
    double e_head = 0.0, e_tail = 0.0;
    for (int i = 64; i < 864; ++i) e_head += (double)buf[i] * buf[i];
    for (int i = 6400; i < 7200; ++i) e_tail += (double)buf[i] * buf[i];
    CHECK(e_head > 0.0 && e_tail > 0.0);
    CHECK(e_tail < e_head * 0.45);
    {
        // tine 模态频率 440*2.756=1212.64 Hz,近端(前 64 ms)强于远端(0.5 s 后)。
        mbox_synth_t a;
        static int16_t late[2048];
        int16_t skip[256];
        mbox_synth_init(&a);
        CHECK(mbox_synth_note_on(&a, 69, 16000));
        for (int i = 0; i < 8000; i += 256) mbox_synth_render(&a, skip, 256); // 丢掉音头
        mbox_synth_render(&a, late, 2048);
        const double early_mag = tone_mag(buf, 1024, 440.0 * 2.756);
        const double late_mag = tone_mag(late, 1024, 440.0 * 2.756);
        CHECK(early_mag > late_mag * 4.0);
        // 基音与失谐泛音也存在。
        const double fund = tone_mag(buf, 1024, 440.0);
        const double bell = tone_mag(buf, 1024, 440.0 * 2.002);
        CHECK(fund > 100.0);
        CHECK(fund > bell * 2.0);
    }

    // --- 单音时长:声部在 gate + release 后立即结束(误差 <= 4 采样) ---
    mbox_synth_init(&s);
    CHECK(mbox_synth_note_on(&s, 76, 1600));
    mbox_synth_render(&s, buf, 1600 + 40);
    CHECK(mbox_synth_active(&s));
    mbox_synth_render(&s, buf, 64);
    CHECK(!mbox_synth_active(&s));

    // --- 静音段严格为 0:休止时渲染 ---
    mbox_synth_init(&s);
    mbox_synth_render(&s, buf, 1024);
    for (int i = 0; i < 1024; ++i) CHECK(buf[i] == 0);

    // --- 精细触发:非法档位/音高拒绝;低音用更慢起音与独立衰减档 ---
    mbox_synth_init(&s);
    CHECK(!mbox_synth_note_on_ex(&s, 60, 100, MBOX_SYNTH_DECAY_LEVELS, false, 256));
    CHECK(!mbox_synth_note_on_ex(&s, 200, 100, MBOX_SYNTH_LEVEL_MELODY_SHORT, false, 256));
    CHECK(mbox_synth_active_count(&s) == 0);
    CHECK(mbox_synth_note_on_ex(&s, 60, 8000, MBOX_SYNTH_LEVEL_BASS_LONG, true, 256));
    CHECK(mbox_synth_active_count(&s) == 1);
    {
        int16_t small[512];
        mbox_synth_render(&s, small, 512);
        int bass_first = abs(small[0]);
        int bass_peak = 0;
        for (int i = 0; i < 512; ++i) {
            const int mag = abs(small[i]);
            if (mag > bass_peak) bass_peak = mag;
        }
        // 12 ms 线性起音:首采样远未到满幅;低音幅度约为旋律的 0.375。
        CHECK(bass_first <= 200);
        CHECK(bass_peak > 300 && bass_peak < 3500);
    }

    // --- 复音:16 声部 + 抢占;新压缩/饱和链路下峰值受控且不出现削平段 ---
    mbox_synth_init(&s);
    for (int n = 0; n < MBOX_SYNTH_VOICES; ++n) {
        CHECK(mbox_synth_note_on(&s, (uint8_t)(48 + n * 3), 16000));
    }
    CHECK(mbox_synth_active_count(&s) == MBOX_SYNTH_VOICES);
    CHECK(mbox_synth_note_on(&s, 84, 16000));
    CHECK(mbox_synth_active_count(&s) == MBOX_SYNTH_VOICES);
    mbox_synth_render(&s, buf, 4096);
    int p2 = 0, flat_runs = 0, run = 0;
    for (int i = 0; i < 4096; ++i) {
        const int v = buf[i];
        const int mag = abs(v);
        CHECK(mag <= OUTPUT_CAP && mag < 32767);
        if (mag > p2) p2 = mag;
        // 硬削平会产生连续相同的极值样本;平滑压缩/饱和不应出现长平台。
        if (mag >= OUTPUT_CAP - 1) {
            if (++run > flat_runs) flat_runs = run;
        } else {
            run = 0;
        }
    }
    CHECK(p2 > 12000 && p2 <= OUTPUT_CAP); // 多声部确实被压缩到安全电平
    CHECK(flat_runs < 4);                   // 没有连续削平平台(破音)

    // --- release_all:声部在 ~96 采样内消失,混响尾巴被清掉 ---
    mbox_synth_release_all(&s);
    mbox_synth_render(&s, buf, RELEASE_SAMPLES + 4);
    CHECK(!mbox_synth_active(&s));
    for (int i = (int)RELEASE_SAMPLES + 1; i < (int)RELEASE_SAMPLES + 4; ++i) CHECK(buf[i] == 0);
    mbox_synth_render(&s, buf, 64);
    for (int i = 0; i < 64; ++i) CHECK(buf[i] == 0);
    CHECK(!mbox_synth_ringing(&s));

    // --- reset:立即清零 ---
    mbox_synth_init(&s);
    CHECK(mbox_synth_note_on(&s, 60, 4000));
    mbox_synth_render(&s, buf, 256);
    mbox_synth_reset(&s);
    CHECK(!mbox_synth_active(&s) && !mbox_synth_ringing(&s));
    mbox_synth_render(&s, buf, 256);
    for (int i = 0; i < 256; ++i) CHECK(buf[i] == 0);

    // --- 空指针防御 ---
    mbox_synth_init(NULL);
    mbox_synth_reset(NULL);
    mbox_synth_release_all(NULL);
    CHECK(!mbox_synth_note_on(NULL, 60, 100));
    CHECK(!mbox_synth_active(NULL));
    CHECK(!mbox_synth_ringing(NULL));
    CHECK(mbox_synth_active_count(NULL) == 0);
    mbox_synth_render(NULL, buf, 16);
    mbox_synth_render(&s, NULL, 16);

    printf("test_mbox_synth: PASS\n");
    return 0;
}
