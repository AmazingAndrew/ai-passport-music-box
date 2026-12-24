// main/mbox_synth.c
#include "mbox_synth.h"

#include <string.h>

#include "mbox_tables.h"

#define ATTACK_SAMPLES MBOX_SYNTH_ATTACK_SAMPLES
#define BASS_ATTACK_SAMPLES MBOX_SYNTH_BASS_ATTACK_SAMPLES
#define RELEASE_SAMPLES MBOX_SYNTH_RELEASE_SAMPLES
#define ATTACK_STEP ((65536 + (int32_t)ATTACK_SAMPLES - 1) / (int32_t)ATTACK_SAMPLES)
#define BASS_ATTACK_STEP ((65536 + (int32_t)BASS_ATTACK_SAMPLES - 1) / (int32_t)BASS_ATTACK_SAMPLES)
#define REVERB_WINDOW MBOX_SYNTH_REVERB_WINDOW
#define DEFAULT_DECAY_LEVEL MBOX_SYNTH_LEVEL_MELODY_MEDIUM

// 三梳状混响参数(参考实现是 2.6 s 卷积 hall,这里用 3 条较短的反馈延迟线
// 在 ESP32-C3 上做整数近似):反馈 0.60 左右,湿声总增益约 0.3。
#define REVERB_FB1_Q8 154
#define REVERB_FB2_Q8 150
#define REVERB_FB3_Q8 145
#define REVERB_WET_Q8 20
#define REVERB_CLAMP 30000

// 主增益 0.852(参考实现 masterGain = 0.85,留 1.4 dB headroom)。
#define MASTER_Q8 218

// 压缩器:阈值 -12 dBFS(8192/32768),3:1;attack ~4 ms,release ~128 ms。
#define COMP_THR 6554
#define COMP_ATTACK_SHIFT 6
#define COMP_RELEASE_SHIFT 11
#define COMP_GAIN_ONE_Q12 4096

// 平滑饱和保护:0.75 FS 以下完全线性,之上按有理曲线渐近逼近 CAP,
// 避免任何硬拐点/削平。
#define SAT_KNEE 24576

enum {
    VOICE_IDLE = 0,
    VOICE_ATTACK,
    VOICE_DECAY,
    VOICE_RELEASE,
};

static inline int32_t abs32(int32_t v)
{
    return v < 0 ? -v : v;
}

static inline int32_t clamp16(int32_t x, int32_t lim)
{
    if (x > lim) return lim;
    if (x < -lim) return -lim;
    return x;
}

static inline int32_t soft_saturate(int32_t x)
{
    const int32_t ax = abs32(x);
    if (ax <= SAT_KNEE) return x;
    const int32_t span = MBOX_SYNTH_OUTPUT_CAP - SAT_KNEE;
    const int32_t d = ax - SAT_KNEE;
    const int32_t y = SAT_KNEE + (int32_t)(((int64_t)span * d) / (d + span));
    return x < 0 ? -y : y;
}

static inline uint32_t next_rng(uint32_t *state)
{
    uint32_t x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    if (x == 0) x = 0x2545F491u;
    *state = x;
    return x;
}

static void voice_start_release(mbox_voice_t *v)
{
    v->state = VOICE_RELEASE;
    v->rel_step = (v->env + (int32_t)RELEASE_SAMPLES - 1) / (int32_t)RELEASE_SAMPLES;
    if (v->rel_step < 1) v->rel_step = 1;
}

void mbox_synth_init(mbox_synth_t *s)
{
    mbox_synth_reset(s);
}

void mbox_synth_reset(mbox_synth_t *s)
{
    if (!s) return;
    memset(s, 0, sizeof(*s));
    s->rng = 0x2545F491u;
    s->comp_env = 0;
}

bool mbox_synth_note_on_ex(mbox_synth_t *s, uint8_t midi, uint32_t gate_samples,
                           uint8_t decay_level, bool bass, uint16_t gain_q8)
{
    if (!s || midi > 127) return false;
    if (decay_level >= MBOX_SYNTH_DECAY_LEVELS) return false;
    if (gate_samples == 0) gate_samples = 1;

    // 优先空闲声部;其次释放中的声部;都在鸣响时抢占剩余门限最短的。
    int pick = -1;
    for (int i = 0; i < MBOX_SYNTH_VOICES; ++i) {
        if (s->voices[i].state == VOICE_IDLE) {
            pick = i;
            break;
        }
    }
    if (pick < 0) {
        for (int i = 0; i < MBOX_SYNTH_VOICES; ++i) {
            if (s->voices[i].state == VOICE_RELEASE) {
                pick = i;
                break;
            }
        }
    }
    if (pick < 0) {
        pick = 0;
        for (int i = 1; i < MBOX_SYNTH_VOICES; ++i) {
            if (s->voices[i].gate_left < s->voices[pick].gate_left) pick = i;
        }
    }

    const uint8_t mask = mbox_partial_mask[midi];
    const int16_t *y0 = mbox_partial_y0_q15[midi];
    const int32_t *a = mbox_partial_a_q15[decay_level][midi];
    const uint16_t *b = mbox_partial_b_q15[decay_level];
    mbox_voice_t *v = &s->voices[pick];

    // 旋律随机力度 ±6%(参考实现 peak = vol * (0.94 + random*0.12));
    // 低音不随机,且按 gain_q8 作和弦/非和弦重音。
    int32_t vel_q8;
    if (bass) {
        vel_q8 = (int32_t)gain_q8;
    } else {
        const uint32_t r = next_rng(&s->rng);
        vel_q8 = 240 + (int32_t)((r >> 16) & 15u) * 2; // 240..270 (0.9375..1.055)
        vel_q8 = (vel_q8 * (int32_t)gain_q8) >> 8;
    }
    const int32_t amp = bass ? MBOX_SYNTH_BASS_AMP : MBOX_SYNTH_VOICE_AMP;

    for (int p = 0; p < MBOX_SYNTH_PARTIALS; ++p) {
        mbox_partial_t *pt = &v->partials[p];
        const bool active = (mask & (1u << p)) && !(bass && p == 2);
        if (!active) {
            pt->active = 0;
            pt->y = 0;
            pt->old = 0;
            pt->a_q15 = 0;
            pt->b_q15 = 0;
            continue;
        }
        // 低音二次谐波权重 0.08,旋律权重 0.14 → y[0] 按 4/7 缩放,并关掉 tine。
        int32_t y0v = y0[p];
        if (bass && p == 1) y0v = (y0v * 4) / 7;
        pt->active = 1;
        pt->old = 0;
        // y[0] 是 "权重 * sin(w)" 的 Q15 值,按声部幅度与力度缩放。
        pt->y = (int32_t)(((int64_t)y0v * amp * vel_q8) >> (15 + 8));
        pt->a_q15 = a[p];
        pt->b_q15 = (int32_t)b[p];
    }
    v->env = 0;
    v->attack_step = bass ? BASS_ATTACK_STEP : ATTACK_STEP;
    v->rel_step = 1;
    v->gate_left = gate_samples;
    v->state = VOICE_ATTACK;
    return true;
}

bool mbox_synth_note_on(mbox_synth_t *s, uint8_t midi, uint32_t gate_samples)
{
    return mbox_synth_note_on_ex(s, midi, gate_samples, DEFAULT_DECAY_LEVEL, false, 256u);
}

void mbox_synth_release_all(mbox_synth_t *s)
{
    if (!s) return;
    for (int i = 0; i < MBOX_SYNTH_VOICES; ++i) {
        mbox_voice_t *v = &s->voices[i];
        if (v->state != VOICE_IDLE && v->state != VOICE_RELEASE) voice_start_release(v);
    }
    s->reverb_busy = 0;
    s->pos1 = s->pos2 = s->pos3 = 0;
    memset(s->comb1, 0, sizeof(s->comb1));
    memset(s->comb2, 0, sizeof(s->comb2));
    memset(s->comb3, 0, sizeof(s->comb3));
    // 声部还在 6 ms 内淡出;此时不再喂混响。
    s->comp_env = 0;
}

bool mbox_synth_active(const mbox_synth_t *s)
{
    return mbox_synth_active_count(s) > 0;
}

bool mbox_synth_ringing(const mbox_synth_t *s)
{
    if (!s) return false;
    return mbox_synth_active_count(s) > 0 || s->reverb_busy > 0;
}

uint8_t mbox_synth_active_count(const mbox_synth_t *s)
{
    if (!s) return 0;
    uint8_t n = 0;
    for (int i = 0; i < MBOX_SYNTH_VOICES; ++i) {
        if (s->voices[i].state != VOICE_IDLE) n++;
    }
    return n;
}

static inline int32_t voice_next(mbox_voice_t *v)
{
    if (v->state == VOICE_IDLE) return 0;

    if (v->state == VOICE_ATTACK) {
        v->env += v->attack_step;
        if (v->env >= 65536) {
            v->env = 65536;
            v->state = VOICE_DECAY;
        }
    } else if (v->state == VOICE_RELEASE) {
        v->env -= v->rel_step;
        if (v->env <= 0) {
            v->env = 0;
            v->state = VOICE_IDLE;
            return 0;
        }
    }

    if (v->state != VOICE_RELEASE && v->gate_left > 0) {
        v->gate_left--;
        if (v->gate_left == 0) voice_start_release(v);
    }

    // 三个阻尼模态并联求和。
    int32_t sum = 0;
    for (int p = 0; p < MBOX_SYNTH_PARTIALS; ++p) {
        mbox_partial_t *pt = &v->partials[p];
        if (!pt->active) continue;
        const int32_t next =
            ((pt->a_q15 * pt->y) >> 15) - ((pt->b_q15 * pt->old) >> 15);
        pt->old = pt->y;
        pt->y = next;
        sum += next;
    }
    return (int32_t)(((int64_t)sum * (int64_t)v->env) >> 16);
}

static inline int32_t reverb_tick(mbox_synth_t *s, int32_t dry)
{
    // 输入先降半幅度,防止高复音时延迟线内部饱和;湿声权重对应补偿。
    const int32_t in = dry >> 1;

    const int32_t c1 = s->comb1[s->pos1];
    int32_t n1 = clamp16(in + ((c1 * REVERB_FB1_Q8) >> 8), REVERB_CLAMP);
    s->comb1[s->pos1] = (int16_t)n1;
    if (++s->pos1 >= (uint16_t)sizeof(s->comb1) / sizeof(s->comb1[0])) s->pos1 = 0;

    const int32_t c2 = s->comb2[s->pos2];
    int32_t n2 = clamp16(in + ((c2 * REVERB_FB2_Q8) >> 8), REVERB_CLAMP);
    s->comb2[s->pos2] = (int16_t)n2;
    if (++s->pos2 >= (uint16_t)sizeof(s->comb2) / sizeof(s->comb2[0])) s->pos2 = 0;

    const int32_t c3 = s->comb3[s->pos3];
    int32_t n3 = clamp16(in + ((c3 * REVERB_FB3_Q8) >> 8), REVERB_CLAMP);
    s->comb3[s->pos3] = (int16_t)n3;
    if (++s->pos3 >= (uint16_t)sizeof(s->comb3) / sizeof(s->comb3[0])) s->pos3 = 0;

    return (int32_t)(((int64_t)(c1 + c2 + c3) * REVERB_WET_Q8) >> 8);
}

static inline int32_t apply_master_compressor(mbox_synth_t *s, int32_t x)
{
    int32_t y = (int32_t)(((int64_t)x * MASTER_Q8) >> 8);
    const int32_t a = abs32(y);
    if (a > s->comp_env) {
        s->comp_env += (a - s->comp_env) >> COMP_ATTACK_SHIFT;
    } else {
        const int32_t d = s->comp_env - a;
        s->comp_env -= d >> COMP_RELEASE_SHIFT;
    }

    if (s->comp_env > COMP_THR) {
        const int32_t over = s->comp_env - COMP_THR;
        const int32_t target_env = COMP_THR + over / 3; // 3:1 压缩
        const int32_t gain_q12 = (int32_t)(((int64_t)target_env << 12) / s->comp_env);
        y = (int32_t)(((int64_t)y * gain_q12) >> 12);
    }
    return soft_saturate(y);
}

void mbox_synth_render(mbox_synth_t *s, int16_t *out, uint32_t frames)
{
    if (!out) return;
    if (!s) {
        for (uint32_t i = 0; i < frames; ++i) out[i] = 0;
        return;
    }
    for (uint32_t i = 0; i < frames; ++i) {
        int32_t sum = 0;
        bool sustaining = false;
        for (int v = 0; v < MBOX_SYNTH_VOICES; ++v) {
            sum += voice_next(&s->voices[v]);
            const uint8_t st = s->voices[v].state;
            if (st == VOICE_ATTACK || st == VOICE_DECAY) sustaining = true;
        }

        // 只在正常发声阶段刷新混响窗口;release_all 后的快速淡出不再续尾音。
        if (sustaining) s->reverb_busy = REVERB_WINDOW;

        int32_t mixed = sum;
        if (s->reverb_busy > 0) {
            mixed += reverb_tick(s, sum);
            s->reverb_busy--;
            if (s->reverb_busy == 0) {
                // 尾音窗口结束:彻底清空,保证之后输出严格为 0。
                s->pos1 = s->pos2 = s->pos3 = 0;
                memset(s->comb1, 0, sizeof(s->comb1));
                memset(s->comb2, 0, sizeof(s->comb2));
                memset(s->comb3, 0, sizeof(s->comb3));
            }
        }
        out[i] = (int16_t)apply_master_compressor(s, mixed);
    }
}
