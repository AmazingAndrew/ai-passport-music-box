// main/mbox_snow.h
// 雪花模拟(纯整数逻辑,可 host 测试)。坐标空间是边长为 MBOX_SNOW_SPACE 的
// 正方形,圆心 MBOX_SNOW_CENTER、有效半径 MBOX_SNOW_RADIUS;UI 只需按比例
// 映射到屏幕上的玻璃罩区域。
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define MBOX_SNOW_SPACE 136
#define MBOX_SNOW_CENTER 68
#define MBOX_SNOW_RADIUS 64
#define MBOX_SNOW_FLAKES 18

typedef struct {
    int32_t x_q8;   // Q8 px
    int32_t y_q8;   // Q8 px
    int16_t vy_q8;  // 基础下落速度,Q8 px/s
    uint8_t phase;  // 左右摆动相位
    uint8_t size;   // 2..4,UI 用 size+1 像素绘制
} mbox_flake_t;

typedef struct {
    mbox_flake_t flakes[MBOX_SNOW_FLAKES];
    uint32_t rng;
} mbox_snow_t;

void mbox_snow_init(mbox_snow_t *s, uint32_t seed);

// wind_x / wind_y: Q8 风力,-256..256,正 = 屏幕右/屏幕下。
void mbox_snow_update(mbox_snow_t *s, uint32_t dt_ms, int16_t wind_x, int16_t wind_y);

// 把 Q8 坐标换算成像素坐标(四舍五入),供 UI 定位雪花对象。
int mbox_snow_px(int32_t q8);

// 给定逻辑坐标是否在圆形玻璃罩内(供测试与复位使用)。
bool mbox_snow_inside(int32_t x_q8, int32_t y_q8);
