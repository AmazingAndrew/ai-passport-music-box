// main/mbox_motion.h
// 体感滤波(纯逻辑,可 host 测试):握持校准、重力估计、摇一摇判定、雪花风力。
//
// 参数在仓库 docs/reference/lewangdev/motion-input-games.md 基础上按真机误触反馈收紧:
//   * 校准:连续 6 个静止样本,|a| 在 6800..9600 counts,逐轴偏离滑动均值 <= 450 counts
//     (有陀螺仪时还要求 |w| <= 14 °/s);有运动就重新计数。
//   * 摇一摇:校准与否都能触发。强摇(任意轴残余/幅值偏差 >= 9000 counts ≈1.10 g、
//     相邻样本跳变 >= 12500 counts 或陀螺 >= 400 °/s)单样本立即触发;
//     普通摇一摇要求 90 ms 内两个合格样本(带重力残余 >= 6500 counts ≈0.79 g 或
//     >= 220 °/s;未校准时用幅值偏差 >= 6500 counts、相邻样本跳变 >= 6500 counts
//     或 >= 280 °/s)。相邻样本跳变判据不依赖已校准重力基线,校准/静置期也放行,
//     避免开机或唤醒后 300 ms 内、以及握持中校准未完成时摇不动。
//     一次触发后 650 ms 内重置重力估计,并在 3 s 内拒绝再次摇晃上发条（含强摇）;
//     样本间隔 > 125 ms 只重置重力估计并重新静置,不解除 3 s 冷却。
//   * 倾斜:横向 = -(aY - baseY),240 counts 死区后线性映射到 Q8 [-256, 256]。
//   * 轻摇(未达摇一摇阈值):残余加速度经低通后叠加成雪花风力。
#pragma once

#include <stdbool.h>
#include <stdint.h>

// 输出风的满量程:±256 = ±1.0。
#define MBOX_MOTION_WIND_FULL 256

typedef struct {
    bool has_gyro; // 输入是否带有效陀螺仪
    uint32_t samples;
    // 校准
    bool calibrated;
    bool degraded; // 4 s 内未完成校准
    int64_t first_ms;
    int64_t last_ms;
    uint8_t cal_count;
    int32_t cal_mean[3];
    int32_t base[3];
    // 倾斜滤波
    int32_t filt[3];
    bool filt_init;
    // 摇一摇
    int32_t grav[3];
    bool grav_init;
    int32_t resid_filt[3];
    bool resid_init;
    // 原始抖动(未校准时也生效):相邻样本逐轴变化
    int16_t prev_a[3];
    bool prev_a_valid;
    int64_t settle_until;
    bool settle_is_gap; // 断流后的静置期:残差判定需等静置结束,避免姿态突变误判
    bool have_candidate;
    int64_t candidate_ms;
    int64_t quiet_until;
    int64_t cooldown_until;
    bool grav_reset_pending;
    // 重复时间戳时回放的缓存
    int16_t last_wind_x;
    int16_t last_wind_y;
    bool last_calibrated;
    bool last_degraded;
} mbox_motion_t;

typedef struct {
    bool calibrated;
    bool degraded;
    bool shaken;   // 仅在判定成立的那一个样本为 true
    int16_t wind_x; // Q8:正 = 屏幕右侧,负 = 左侧
    int16_t wind_y; // Q8:正 = 屏幕上方? 见实现(用于雪花纵向扰动)
} mbox_motion_out_t;

void mbox_motion_init(mbox_motion_t *m, bool has_gyro);

// 喂一个 25 ms 左右的样本。now_ms 为本地单调毫秒时钟。
// 同一时间戳的重复样本被忽略(返回上一次输出,shaken=false)。
mbox_motion_out_t mbox_motion_feed(mbox_motion_t *m, int64_t now_ms,
                                   const int16_t accel[3], const int16_t gyro[3]);
