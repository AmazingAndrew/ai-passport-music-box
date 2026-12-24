// main/mbox_wind.h
// 上发条棘轮音效(纯整数,16 kHz 单声道,可 host 测试)。
//
// 参考 SilentNight-StickS3 的 WinterAudio::wind():每次上发条播放 480 ms
// (7680 采样)的一圈。12 枚棘轮齿每 40 ms(640 采样)拨动一次,最后在第
// 11 个齿位(7040 采样)落锁并加强;每次拨动是噪声激励,经过
// ring = 1.51*metal - 0.917*metalOld + impulse 的金属谐振器产生"咔嗒"声。
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define MBOX_WIND_SAMPLE_RATE 16000u

typedef struct {
    uint32_t rng;
    uint32_t wind_sample; // 当前这一圈的采样位置 0..7679
    uint8_t pending;      // 排队的上发条圈数(连按最多叠 4 圈)
    uint16_t tail;        // 一圈结束后的金属余振采样数
    int32_t ratchet;      // Q15 棘轮包络
    int32_t metal;        // Q15 谐振器状态
    int32_t metal_old;
    bool active;
} mbox_wind_t;

void mbox_wind_init(mbox_wind_t *w);
// 触发一次上发条(正在响时继续排在当前圈之后,最多叠 4 圈)。
void mbox_wind_trigger(mbox_wind_t *w);
bool mbox_wind_active(const mbox_wind_t *w);
// 把上发条音效叠加到 16-bit PCM 上(保持原音量;不活跃时不改动缓冲)。
void mbox_wind_render(mbox_wind_t *w, int16_t *pcm, uint32_t frames);
