// main/mbox_synth.h
// 八音盒音色合成器(纯整数逻辑,无 ESP-IDF/LVGL 依赖,可 host 测试)。
//
// 参照 window-of-winter-snow 的八音盒合成思路(仅借鉴算法与参数,不复制代码):
//   1) 基音 sine;
//   2) 轻微失谐的 2.002 次泛音(参考实现里的 triangle 泛音,低增益 0.14);
//   3) 2.756 次非整数倍金属敲击模态 "tine"(仅基频 < 1600 Hz,快速衰减),
//      取代原来的宽带敲击噪声;
//   4) 4 ms 线性起音(从 0 附近 ramp,避免直流跳变爆音)、按模态指数自然衰减、
//      6 ms 释放;每个音符带 ±6% 随机力度;
//   5) 末端链路:三梳状短混响(wet≈0.3) → 主增益 0.85 → 软拐点压缩(阈值
//      -12 dBFS、3:1、约 4 ms attack / 128 ms release) → 平滑饱和保护。
//
// 破音根因(旧实现):MBOX_SYNTH_VOICE_AMP=7600 乘以四个模态权重和 1.46 后,
// 单个音符峰值就达到 ~11000(0.34 FS),多个音符叠加后大量样本进入
// soft_limit 的 4:1 压缩乃至硬拐点 11400,波形被削平产生失真;另外每音都叠加
// 一阵随机敲击噪声,16 个声部同时发声时噪声总线也会堆积。新实现把单音峰值
// 降到 ~0.17 FS,并改用真正的带包络压缩器 + 平滑饱和,任何声部叠加都不会削波。
//
// 共 16 个声部;所有系数在表里预计算,采样循环内没有浮点和 libm。
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define MBOX_SYNTH_VOICES 16
#define MBOX_SYNTH_PARTIALS 3
#define MBOX_SYNTH_SAMPLE_RATE 16000u
#define MBOX_SYNTH_ATTACK_SAMPLES 64u     // 4 ms(旋律)
#define MBOX_SYNTH_BASS_ATTACK_SAMPLES 192u // 12 ms(低音/和弦)
#define MBOX_SYNTH_RELEASE_SAMPLES 96u    // 6 ms
#define MBOX_SYNTH_REVERB_WINDOW 19200u   // 1.2 s 尾音窗口上限
#define MBOX_SYNTH_OUTPUT_CAP 32400       // 软保护渐近上限(<1 FS,绝不硬削平)

// 单个音符基频峰值(约 0.125 FS,Q0)。三个模态权重和约 1.38,
// 单音峰值约 5650(0.17 FS),为多音叠加留出足够 headroom。
#define MBOX_SYNTH_VOICE_AMP 4096
// 低音/和弦:参考项目 vol=0.042 相对旋律基准 0.112 → 0.375 × 4096 ≈ 1536。
#define MBOX_SYNTH_BASS_AMP 1536

// 预计算衰减档位:0..3 旋律(短/中/长/保持),4..6 低音(短/中/长)。
// 档位越靠后余音越长;实际每档 A/B 系数见 mbox_tables.h。
#define MBOX_SYNTH_DECAY_LEVELS 7
#define MBOX_SYNTH_LEVEL_MELODY_SHORT 0
#define MBOX_SYNTH_LEVEL_MELODY_MEDIUM 1
#define MBOX_SYNTH_LEVEL_MELODY_LONG 2
#define MBOX_SYNTH_LEVEL_MELODY_HOLD 3
#define MBOX_SYNTH_LEVEL_BASS_SHORT 4
#define MBOX_SYNTH_LEVEL_BASS_MEDIUM 5
#define MBOX_SYNTH_LEVEL_BASS_LONG 6

typedef struct {
    int32_t y;     // 模态当前样本
    int32_t old;   // 模态上一样本
    int32_t a_q15; // 2 * r * cos(w),Q15
    int32_t b_q15; // r^2,Q15
    uint8_t active;
} mbox_partial_t;

typedef struct {
    mbox_partial_t partials[MBOX_SYNTH_PARTIALS];
    int32_t env;        // 门限包络 Q16,0..65536
    int32_t attack_step;// 起音阶段每采样增量(旋律 4 ms / 低音 12 ms)
    int32_t rel_step;   // 释放阶段每采样减量
    uint32_t gate_left; // 距离进入释放阶段的采样数
    uint8_t state;      // 0=空闲 1=起音 2=衰减 3=释放
} mbox_voice_t;

typedef struct {
    mbox_voice_t voices[MBOX_SYNTH_VOICES];
    uint32_t rng;          // xorshift 状态(随机力度)
    int32_t comp_env;      // 压缩器包络检测器(绝对值,线性)
    uint32_t reverb_busy;  // 混响还需运行的采样数(0 = 静音)
    uint16_t pos1, pos2, pos3;
    int16_t comb1[592];    // 37 ms @16k
    int16_t comb2[848];    // 53 ms
    int16_t comb3[1168];   // 73 ms
} mbox_synth_t;

void mbox_synth_init(mbox_synth_t *s);

// 触发一个音符(优先空闲声部,其次释放中的声部,最后抢占剩余门限最短的声部)。
// gate_samples 为按住时长。返回 false 表示 midi 超出 0..127。
// 使用默认旋律衰减档和单位力度,供不关心时值的调用方使用。
bool mbox_synth_note_on(mbox_synth_t *s, uint8_t midi, uint32_t gate_samples);

// 精细触发:decay_level 为 MBOX_SYNTH_LEVEL_* 档位;bass=true 时使用低音音色
// (基音 + 0.08×二次谐波,无 tine、12 ms 起音、0.375 幅度);gain_q8 为旋律
// 力度倍率 Q8(256=1.0,参考项目有和弦 1.08 / 无和弦 0.90;低音忽略随机力度)。
// decay_level 越界或 midi 越界返回 false。
bool mbox_synth_note_on_ex(mbox_synth_t *s, uint8_t midi, uint32_t gate_samples,
                           uint8_t decay_level, bool bass, uint16_t gain_q8);

// 所有正在发声的声部进入快速释放(用于暂停/停止),并清掉混响尾巴。
void mbox_synth_release_all(mbox_synth_t *s);

// 立即静音(清空所有声部与混响)。
void mbox_synth_reset(mbox_synth_t *s);

// 是否仍有声部在发声(不含纯混响尾巴)。
bool mbox_synth_active(const mbox_synth_t *s);
// 是否仍有任何声音(声部或混响尾巴)。
bool mbox_synth_ringing(const mbox_synth_t *s);
uint8_t mbox_synth_active_count(const mbox_synth_t *s);

// 渲染 frames 个 16-bit 单声道采样。
void mbox_synth_render(mbox_synth_t *s, int16_t *out, uint32_t frames);
