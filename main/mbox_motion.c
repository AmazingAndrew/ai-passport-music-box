// main/mbox_motion.c
#include "mbox_motion.h"

#include <string.h>

// 参数(取自 docs/reference/lewangdev/motion-input-games.md 的 ±4g / ±512°/s 档)
#define ACCEL_G_LOW 6800
#define ACCEL_G_HIGH 9600
#define CAL_SAMPLES 6
#define CAL_SPREAD 450
#define GYRO_STILL (14 * 64)
#define CAL_TIMEOUT_MS 4000
// 摇一摇阈值按"刻意摇动"标定。真机反馈旧阈值（0.63 g / 160°/s）日常握持仍易误触，
// 现提高约三成：普通摇需 90 ms 内两次合格样本（>=0.79 g 或 >=220°/s），
// 强摇（>=1.10 g 或 >=400°/s）单样本立即触发。
#define SHAKE_PER_AXIS 6500       // ~0.79 g
#define SHAKE_GYRO (220 * 64)     // 220°/s
#define SHAKE_STRONG_PER_AXIS 9000 // ~1.10 g
#define SHAKE_STRONG_GYRO (400 * 64)
// 未校准(或刚唤醒重新标定)时的原料阈值,不依赖重力基线。
#define RAW_DEV_QUAL 6500
#define RAW_GYRO_QUAL (280 * 64)
#define RAW_JERK_QUAL 6500
#define RAW_DEV_STRONG 9000
#define RAW_JERK_STRONG 12500
#define SHAKE_WINDOW_MS 90
// 650 ms 只用于让手部动作停下并重置重力估计；真正限制再次上发条的是 3 s 冷却。
#define SHAKE_QUIET_MS 650
#define SHAKE_COOLDOWN_MS 3000
#define SHAKE_SETTLE_MS 300
#define WAKE_SETTLE_MS 150
#define GAP_RESET_MS 125

// ±4 g 档:1 g = 8192 counts;用幅值平方与阈值比较,避免开方。
#define ACCEL_ONE_G 8192
#define MAG2_LOW(dev) ((int64_t)(ACCEL_ONE_G - (dev)) * (ACCEL_ONE_G - (dev)))
#define MAG2_HIGH(dev) ((int64_t)(ACCEL_ONE_G + (dev)) * (ACCEL_ONE_G + (dev)))


#define TILT_DEADBAND 240
#define TILT_FULL 2400
#define INERT_DEADBAND 150
#define INERT_FULL 1500

static int32_t abs32(int32_t v) { return v < 0 ? -v : v; }

static int32_t clamp32(int32_t v, int32_t lo, int32_t hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static int16_t deadband_q8(int32_t value, int32_t deadband, int32_t full)
{
    if (value > deadband) {
        int32_t span = value - deadband;
        int32_t max_span = full - deadband;
        if (span >= max_span) return MBOX_MOTION_WIND_FULL;
        return (int16_t)((span * MBOX_MOTION_WIND_FULL) / max_span);
    }
    if (value < -deadband) {
        int32_t span = -value - deadband;
        int32_t max_span = full - deadband;
        if (span >= max_span) return -MBOX_MOTION_WIND_FULL;
        return (int16_t)(-(span * MBOX_MOTION_WIND_FULL) / max_span);
    }
    return 0;
}

static int32_t max_abs3(const int16_t g[3])
{
    int32_t m = 0;
    for (int i = 0; i < 3; ++i) {
        const int32_t v = abs32(g[i]);
        if (v > m) m = v;
    }
    return m;
}

// 摇一摇统一判定:强摇单样本立即触发并绕过静置期;普通摇需要 90 ms 内
// 两个合格样本。触发后 650 ms 只用于重力估计静置,3 s 内拒绝再次摇晃上发条。
static bool shake_step(mbox_motion_t *m, int64_t now_ms, bool qual, bool strong,
                       bool bypass_settle)
{
    if (now_ms < m->quiet_until || now_ms < m->cooldown_until) {
        m->have_candidate = false;
        return false;
    }
    bool shaken = false;
    if (strong) {
        shaken = true;
        m->have_candidate = false;
    } else if (qual && (bypass_settle || now_ms >= m->settle_until)) {
        if (m->have_candidate && now_ms - m->candidate_ms <= SHAKE_WINDOW_MS) {
            shaken = true;
            m->have_candidate = false;
        } else {
            m->have_candidate = true;
            m->candidate_ms = now_ms;
        }
    } else if (m->have_candidate && now_ms - m->candidate_ms > SHAKE_WINDOW_MS) {
        m->have_candidate = false;
    }
    if (shaken) {
        m->quiet_until = now_ms + SHAKE_QUIET_MS;
        m->cooldown_until = now_ms + SHAKE_COOLDOWN_MS;
        m->grav_reset_pending = m->calibrated;
    }
    return shaken;
}

void mbox_motion_init(mbox_motion_t *m, bool has_gyro)
{
    if (!m) return;
    memset(m, 0, sizeof(*m));
    m->has_gyro = has_gyro;
}

static void reset_gravity_tracking(mbox_motion_t *m, int64_t now_ms)
{
    m->grav_init = false;
    m->resid_init = false;
    m->have_candidate = false;
    m->settle_until = now_ms + SHAKE_SETTLE_MS;
    m->settle_is_gap = true;
    m->quiet_until = 0;
    // 断流只重置重力姿态，不清除 3 s 上发条冷却。
    m->grav_reset_pending = false;
    m->prev_a_valid = false;
}

mbox_motion_out_t mbox_motion_feed(mbox_motion_t *m, int64_t now_ms,
                                   const int16_t accel[3], const int16_t gyro[3])
{
    mbox_motion_out_t out = {0};
    if (!m || !accel) return out;

    if (m->samples == 0) {
        m->first_ms = now_ms;
        m->last_ms = now_ms;
        m->settle_until = now_ms + WAKE_SETTLE_MS;
        m->quiet_until = 0;
    } else if (now_ms == m->last_ms) {
        out.calibrated = m->last_calibrated;
        out.degraded = m->last_degraded;
        out.wind_x = m->last_wind_x;
        out.wind_y = m->last_wind_y;
        return out; // 重复样本
    } else if (now_ms - m->last_ms > GAP_RESET_MS) {
        // 断流:重置重力估计与静置期,滤波也重新起算,避免旧姿态残留。
        reset_gravity_tracking(m, now_ms);
        m->filt_init = false;
    }
    m->samples++;
    m->last_ms = now_ms;

    const int32_t a[3] = {accel[0], accel[1], accel[2]};
    const int64_t mag2 = (int64_t)a[0] * a[0] + (int64_t)a[1] * a[1] + (int64_t)a[2] * a[2];

    int32_t max_jerk = 0;
    if (m->prev_a_valid) {
        for (int i = 0; i < 3; ++i) {
            const int32_t d = abs32(a[i] - (int32_t)m->prev_a[i]);
            if (d > max_jerk) max_jerk = d;
        }
    }
    for (int i = 0; i < 3; ++i) m->prev_a[i] = (int16_t)a[i];
    m->prev_a_valid = true;

    const int32_t gyro_max = (m->has_gyro && gyro) ? max_abs3(gyro) : 0;
    const bool raw_qual = gyro_max >= RAW_GYRO_QUAL || max_jerk >= RAW_JERK_QUAL ||
                          mag2 <= MAG2_LOW(RAW_DEV_QUAL) || mag2 >= MAG2_HIGH(RAW_DEV_QUAL);
    const bool raw_strong = gyro_max >= SHAKE_STRONG_GYRO || max_jerk >= RAW_JERK_STRONG ||
                            mag2 <= MAG2_LOW(RAW_DEV_STRONG) ||
                            mag2 >= MAG2_HIGH(RAW_DEV_STRONG);

    if (!m->calibrated) {
        // 校准还没完成(握持中/刚唤醒)也能识别摇一摇,且不受静置期拦截。
        out.shaken = shake_step(m, now_ms, raw_qual, raw_strong, true);
        const bool plausible = mag2 >= (int64_t)ACCEL_G_LOW * ACCEL_G_LOW &&
                               mag2 <= (int64_t)ACCEL_G_HIGH * ACCEL_G_HIGH;
        bool gyro_ok = true;
        if (m->has_gyro && gyro) {
            for (int i = 0; i < 3; ++i) {
                if (abs32(gyro[i]) > GYRO_STILL) gyro_ok = false;
            }
        }
        if (plausible && gyro_ok) {
            bool steady = true;
            if (m->cal_count > 0) {
                for (int i = 0; i < 3; ++i) {
                    const int32_t avg = m->cal_mean[i] / (int32_t)m->cal_count;
                    if (abs32(a[i] - avg) > CAL_SPREAD) steady = false;
                }
            }
            if (!steady) {
                // 有运动:从当前样本重新开始计数。
                for (int i = 0; i < 3; ++i) m->cal_mean[i] = a[i];
                m->cal_count = 1;
            } else {
                if (m->cal_count == 0) {
                    for (int i = 0; i < 3; ++i) m->cal_mean[i] = a[i];
                    m->cal_count = 1;
                } else {
                    for (int i = 0; i < 3; ++i) m->cal_mean[i] += a[i];
                    m->cal_count++;
                    if (m->cal_count >= CAL_SAMPLES) {
                        for (int i = 0; i < 3; ++i) {
                            m->base[i] = m->cal_mean[i] / (int32_t)m->cal_count;
                            m->filt[i] = m->base[i];
                            m->grav[i] = m->base[i];
                        }
                        m->grav_init = true;
                        m->resid_init = false;
                        m->filt_init = true;
                        m->calibrated = true;
                        m->settle_until = now_ms + SHAKE_SETTLE_MS;
                        m->settle_is_gap = false;
                        m->have_candidate = false;
                    }
                }
            }
        } else {
            m->cal_count = 0;
        }
        if (!m->calibrated && now_ms - m->first_ms >= CAL_TIMEOUT_MS) m->degraded = true;
        out.calibrated = m->calibrated;
        out.degraded = m->degraded;
        out.wind_x = 0;
        out.wind_y = 0;
        m->last_calibrated = out.calibrated;
        m->last_degraded = out.degraded;
        m->last_wind_x = 0;
        m->last_wind_y = 0;
        return out;
    }

    // --- 倾斜:低通后的重力方向相对握持基线的偏移 ---
    if (!m->filt_init) {
        for (int i = 0; i < 3; ++i) m->filt[i] = a[i];
        m->filt_init = true;
    }
    for (int i = 0; i < 3; ++i) m->filt[i] += (a[i] - m->filt[i]) >> 3;

    // --- 摇一摇与轻摇:缓慢重力估计 + 残余 ---
    if (m->grav_reset_pending && now_ms >= m->quiet_until) {
        for (int i = 0; i < 3; ++i) m->grav[i] = a[i];
        m->grav_init = true;
        m->resid_init = false;
        m->have_candidate = false;
        m->grav_reset_pending = false;
    }
    if (!m->grav_init) {
        for (int i = 0; i < 3; ++i) m->grav[i] = a[i];
        m->grav_init = true;
        m->resid_init = false;
    }
    if (now_ms >= m->quiet_until && now_ms >= m->settle_until) {
        for (int i = 0; i < 3; ++i) m->grav[i] += (a[i] - m->grav[i]) >> 6;
    }

    int32_t resid[3];
    int32_t max_resid = 0;
    for (int i = 0; i < 3; ++i) {
        resid[i] = a[i] - m->grav[i];
        max_resid = max_resid > abs32(resid[i]) ? max_resid : abs32(resid[i]);
    }
    if (!m->resid_init) {
        for (int i = 0; i < 3; ++i) m->resid_filt[i] = resid[i];
        m->resid_init = true;
    }
    for (int i = 0; i < 3; ++i) m->resid_filt[i] += (resid[i] - m->resid_filt[i]) >> 2;

    const bool turn = gyro_max >= SHAKE_GYRO;
    // 已校准时以重力残差/角速度为准(不再用样本跳变,避免单次尖峰往返误判);
    // 残差判定在静置期也放行,保证校准刚完成时摇晃仍有响应。
    const bool qual = max_resid >= SHAKE_PER_AXIS || turn;
    const bool strong = max_resid >= SHAKE_STRONG_PER_AXIS ||
                        gyro_max >= SHAKE_STRONG_GYRO || raw_strong;
    const bool shaken = shake_step(m, now_ms, qual, strong, !m->settle_is_gap);

    // --- 风力:持续倾斜 + 残余惯性(轻摇影响雪花轨迹) ---
    const int32_t tilt_x = -(m->filt[1] - m->base[1]);
    const int32_t tilt_y = (m->filt[0] - m->base[0]);
    const int32_t inert_x = -m->resid_filt[1];
    const int32_t inert_y = m->resid_filt[0];
    int32_t wx = deadband_q8(tilt_x, TILT_DEADBAND, TILT_FULL) +
                 deadband_q8(clamp32(inert_x, -INERT_FULL, INERT_FULL), INERT_DEADBAND, INERT_FULL);
    int32_t wy = deadband_q8(tilt_y, TILT_DEADBAND, TILT_FULL) +
                 deadband_q8(clamp32(inert_y, -INERT_FULL, INERT_FULL), INERT_DEADBAND, INERT_FULL);
    wx = clamp32(wx, -MBOX_MOTION_WIND_FULL, MBOX_MOTION_WIND_FULL);
    wy = clamp32(wy, -MBOX_MOTION_WIND_FULL, MBOX_MOTION_WIND_FULL);

    out.calibrated = true;
    out.degraded = false;
    out.shaken = shaken;
    out.wind_x = (int16_t)wx;
    out.wind_y = (int16_t)wy;

    m->last_calibrated = out.calibrated;
    m->last_degraded = out.degraded;
    m->last_wind_x = out.wind_x;
    m->last_wind_y = out.wind_y;
    return out;
}
