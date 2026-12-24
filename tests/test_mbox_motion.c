// tests/test_mbox_motion.c —— 体感滤波:校准、重复时间戳、摇一摇冷却、倾斜风力、断流。
#include <stdio.h>
#include <string.h>

#include "mbox_motion.h"

#define CHECK(cond)                                                                  \
    do {                                                                             \
        if (!(cond)) {                                                               \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            return 1;                                                                \
        }                                                                            \
    } while (0)

#define G 8192

static const int16_t GYRO_ZERO[3] = { 0, 0, 0 };

// 以 25 ms 步进喂静止样本,直到校准完成(最多 n 个样本)。
static int calibrate(mbox_motion_t *m, bool has_gyro, int64_t *t_ms, int n)
{
    if (m->has_gyro != has_gyro) return 0; // 防止调用方传错模式
    const int16_t accel[3] = { 0, 0, G };
    for (int i = 0; i < n; ++i) {
        *t_ms += 25;
        mbox_motion_out_t out = mbox_motion_feed(m, *t_ms, accel, GYRO_ZERO);
        if (out.calibrated) return 1;
    }
    return 0;
}

int main(void)
{
    mbox_motion_t m;
    int64_t t = 1000;

    // --- 6 个静止样本完成校准;校准后静置无摇动、无风 ---
    mbox_motion_init(&m, true);
    const int16_t rest[3] = { 0, 0, G };
    for (int i = 0; i < 5; ++i) {
        t += 25;
        mbox_motion_out_t o = mbox_motion_feed(&m, t, rest, GYRO_ZERO);
        CHECK(!o.calibrated);
    }
    t += 25;
    mbox_motion_out_t o = mbox_motion_feed(&m, t, rest, GYRO_ZERO);
    CHECK(o.calibrated && !o.degraded && !o.shaken);
    CHECK(o.wind_x == 0 && o.wind_y == 0);
    // 校准后静置 300 ms 的静置期里,再喂静止样本也不产生摇动。
    for (int i = 0; i < 12; ++i) {
        t += 25;
        o = mbox_motion_feed(&m, t, rest, GYRO_ZERO);
        CHECK(!o.shaken && o.calibrated);
    }
    CHECK(o.wind_x == 0 && o.wind_y == 0);

    // --- 重复时间戳被忽略:不推进、不乱报 ---
    o = mbox_motion_feed(&m, t, rest, GYRO_ZERO);
    CHECK(!o.shaken);
    CHECK(m.samples > 0);
    const uint32_t samples_before = m.samples;
    o = mbox_motion_feed(&m, t, rest, GYRO_ZERO);
    CHECK(m.samples == samples_before);
    CHECK(!o.shaken && o.calibrated);

    // --- 收紧后的普通阈值：5600 counts(旧阈值)连续两次也不再触发 ---
    mbox_motion_t below_m;
    int64_t tbelow = 1000;
    mbox_motion_init(&below_m, true);
    CHECK(calibrate(&below_m, true, &tbelow, 10));
    const int16_t below[3] = { 5600, 0, G };
    tbelow += 25;
    o = mbox_motion_feed(&below_m, tbelow, below, GYRO_ZERO);
    CHECK(!o.shaken);
    tbelow += 25;
    o = mbox_motion_feed(&below_m, tbelow, below, GYRO_ZERO);
    CHECK(!o.shaken);

    // --- 单次尖峰不算摇一摇(需要 90 ms 内两个合格样本) ---
    // 7000 counts ≈ 0.85 g:达到新普通阈值 6500,但低于强摇阈值 9000。
    mbox_motion_t shake_m;
    int64_t tshake = 2000;
    mbox_motion_init(&shake_m, true);
    CHECK(calibrate(&shake_m, true, &tshake, 10));
    const int16_t spike[3] = { 7000, 0, G };
    tshake += 25;
    o = mbox_motion_feed(&shake_m, tshake, spike, GYRO_ZERO);
    CHECK(!o.shaken);
    for (int i = 0; i < 6; ++i) { // 恢复静止,超过 90 ms 窗口
        tshake += 25;
        o = mbox_motion_feed(&shake_m, tshake, rest, GYRO_ZERO);
        CHECK(!o.shaken);
    }

    // --- 持续摇:两样本计一次,之后 3 s 冷却内不再触发(强摇也不行) ---
    tshake += 25;
    o = mbox_motion_feed(&shake_m, tshake, spike, GYRO_ZERO);
    CHECK(!o.shaken);
    tshake += 25;
    o = mbox_motion_feed(&shake_m, tshake, spike, GYRO_ZERO);
    CHECK(o.shaken);
    const int64_t shake_t = tshake;
    const int16_t gyro_strong[3] = { 0, 0, 26000 }; // ~406 °/s >= 400 °/s
    // 2.8 s 内持续静止,3 s 冷却未满。
    for (int i = 0; i < 112; ++i) { // 2800 ms
        tshake += 25;
        o = mbox_motion_feed(&shake_m, tshake, rest, GYRO_ZERO);
        CHECK(!o.shaken);
    }
    // 2.825 s..2.975 s:强摇样本也必须被冷却拦截。
    for (int i = 0; i < 7; ++i) {
        tshake += 25;
        o = mbox_motion_feed(&shake_m, tshake, rest, gyro_strong);
        CHECK(!o.shaken);
    }
    CHECK(tshake == shake_t + 2975);
    // 恰好 3 s 后才恢复(此时强摇单样本可立即触发)。
    tshake += 25;
    CHECK(tshake == shake_t + 3000);
    o = mbox_motion_feed(&shake_m, tshake, rest, gyro_strong);
    CHECK(o.shaken);
    // 冷却期的重置不产生尾巴摇动:继续静止不重复触发。
    for (int i = 0; i < 20; ++i) {
        tshake += 25;
        o = mbox_motion_feed(&shake_m, tshake, rest, GYRO_ZERO);
        CHECK(!o.shaken);
    }

    // --- 陀螺仪阈值:旧 187°/s 不再触发,新普通阈值 220°/s 连续两次触发 ---
    mbox_motion_t gyro_m;
    int64_t tgyro = 1000;
    mbox_motion_init(&gyro_m, true);
    CHECK(calibrate(&gyro_m, true, &tgyro, 10));
    const int16_t gyro_old[3] = { 0, 0, 12000 }; // ~187 °/s < 220 °/s
    tgyro += 25;
    o = mbox_motion_feed(&gyro_m, tgyro, rest, gyro_old);
    CHECK(!o.shaken);
    tgyro += 25;
    o = mbox_motion_feed(&gyro_m, tgyro, rest, gyro_old);
    CHECK(!o.shaken);
    const int16_t gyro_fast[3] = { 0, 0, 15000 }; // ~234 °/s >= 220 °/s
    tgyro += 25;
    o = mbox_motion_feed(&gyro_m, tgyro, rest, gyro_fast);
    CHECK(!o.shaken);
    tgyro += 25;
    o = mbox_motion_feed(&gyro_m, tgyro, rest, gyro_fast);
    CHECK(o.shaken);

    // --- 倾斜:左右倾改变重力方向 → 风力方向正确、限幅 ---
    mbox_motion_t tilt_m;
    int64_t tt = 500;
    mbox_motion_init(&tilt_m, false); // 无陀螺仪也应能校准
    CHECK(calibrate(&tilt_m, false, &tt, 10));
    // 向右倾:硬件 +X 读数增大;tilt_x = -(filt[1]-base[1]) 用 Y 轴,
    // 因此改 Y 轴验证：aY 从 0 → +1200,wind_x 应为负(屏幕左风)。
    const int16_t tilt_y[3] = { 0, 1200, G };
    for (int i = 0; i < 40; ++i) {
        tt += 25;
        o = mbox_motion_feed(&tilt_m, tt, tilt_y, GYRO_ZERO);
        CHECK(!o.shaken);
    }
    CHECK(o.calibrated);
    CHECK(o.wind_x < -40); // 有明确风力且方向为负

    // 极端倾斜 → 钳制在 ±256。
    const int16_t tilt_huge[3] = { 0, 6000, G };
    for (int i = 0; i < 80; ++i) {
        tt += 25;
        o = mbox_motion_feed(&tilt_m, tt, tilt_huge, GYRO_ZERO);
    }
    CHECK(o.wind_x >= -256 && o.wind_x <= 256);
    CHECK(o.wind_x < -200);

    // 回到基线:死区 240 counts 内风力回到 0。
    const int16_t back[3] = { 0, 0, G };
    for (int i = 0; i < 240; ++i) {
        tt += 25;
        o = mbox_motion_feed(&tilt_m, tt, back, GYRO_ZERO);
    }
    CHECK(o.wind_x >= -20 && o.wind_x <= 20);

    // --- 125 ms 断流:重置重力估计并重新静置,不误判摇一摇 ---
    mbox_motion_t gap_m;
    int64_t tg = 2000;
    mbox_motion_init(&gap_m, false);
    CHECK(calibrate(&gap_m, false, &tg, 10));
    for (int i = 0; i < 12; ++i) {
        tg += 25;
        (void)mbox_motion_feed(&gap_m, tg, rest, GYRO_ZERO);
    }
    tg += 300; // 断流 > 125 ms,且直接落在静止姿态下
    o = mbox_motion_feed(&gap_m, tg, rest, GYRO_ZERO);
    CHECK(!o.shaken && o.calibrated);
    // 刚断流后的 300 ms 静置期内,即使有残余晃动也不触发摇一摇。
    const int16_t jolt[3] = { 4000, 0, G };
    for (int i = 0; i < 6; ++i) {
        tg += 25;
        o = mbox_motion_feed(&gap_m, tg, jolt, GYRO_ZERO);
        CHECK(!o.shaken);
    }

    // --- 样本断流只重置重力估计,不清除 3 s 上发条冷却 ---
    mbox_motion_t gap_cool;
    int64_t tgc = 3000;
    mbox_motion_init(&gap_cool, true);
    CHECK(calibrate(&gap_cool, true, &tgc, 10));
    tgc += 25;
    o = mbox_motion_feed(&gap_cool, tgc, rest, gyro_strong);
    CHECK(o.shaken);
    tgc += 300; // 断流 > 125 ms
    o = mbox_motion_feed(&gap_cool, tgc, rest, GYRO_ZERO);
    CHECK(!o.shaken);
    tgc += 25; // 仍远早于触发后 3 s
    o = mbox_motion_feed(&gap_cool, tgc, rest, gyro_strong);
    CHECK(!o.shaken);

    // --- 校准失败路径:持续晃动 4 s → degraded,不校准 ---
    mbox_motion_t bad;
    int64_t tb = 0;
    mbox_motion_init(&bad, true);
    bool degraded = false;
    for (int i = 0; i < 200; ++i) { // 5 s
        tb += 25;
        const int16_t noisy[3] = { (i % 2) ? (int16_t)3000 : (int16_t)-3000, 0, G };
        o = mbox_motion_feed(&bad, tb, noisy, GYRO_ZERO);
        if (o.degraded) degraded = true;
        CHECK(!o.calibrated);
    }
    CHECK(degraded);

    // --- 有陀螺仪时,静止判定要求角速度 <= 14°/s(896 counts) ---
    mbox_motion_t gy;
    int64_t ty = 0;
    mbox_motion_init(&gy, true);
    const int16_t gyro_busy[3] = { 1200, 0, 0 }; // ~18.75 °/s > 14 °/s
    for (int i = 0; i < 10; ++i) {
        ty += 25;
        o = mbox_motion_feed(&gy, ty, rest, gyro_busy);
        CHECK(!o.calibrated);
    }
    CHECK(calibrate(&gy, true, &ty, 10)); // 陀螺仪安静后正常校准

    // --- 加速度幅值不在 0.83g..1.17g 之间(如自由落体)不参与校准 ---
    mbox_motion_t freefall;
    int64_t tf = 0;
    mbox_motion_init(&freefall, false);
    const int16_t low_g[3] = { 0, 0, 1000 };
    for (int i = 0; i < 20; ++i) {
        tf += 25;
        o = mbox_motion_feed(&freefall, tf, low_g, GYRO_ZERO);
        CHECK(!o.calibrated);
    }

    // --- 校准未完成(例如刚唤醒重新标定)时,强摇单样本也立即触发 ---
    mbox_motion_t wake;
    int64_t tw = 100;
    mbox_motion_init(&wake, true);
    o = mbox_motion_feed(&wake, tw, rest, GYRO_ZERO);
    CHECK(!o.calibrated && !o.shaken);
    tw += 25;
    o = mbox_motion_feed(&wake, tw, rest, gyro_strong);
    CHECK(!o.calibrated && o.shaken); // 静置期 + 未校准都不拦截强摇
    // 3 s 冷却内持续猛摇只算一次;满 3 s 后可再次触发。
    int wake_shakes = 1;
    for (int i = 0; i < 120; ++i) { // 3000 ms
        tw += 25;
        o = mbox_motion_feed(&wake, tw, rest, gyro_strong);
        if (o.shaken) wake_shakes++;
        CHECK(!o.calibrated);
    }
    CHECK(wake_shakes == 2);

    // --- 开机/唤醒后的校准与静置期内,普通力度摇动也能触发 ---
    mbox_motion_t early;
    int64_t te = 0;
    mbox_motion_init(&early, false);
    o = mbox_motion_feed(&early, te, rest, NULL); // 第 1 个校准样本,进入静置期
    CHECK(!o.calibrated && !o.shaken);
    // 轻晃(3200 counts)应保持安静;足够明显的两次跳变才触发。
    const int16_t light[3] = { 0, 3200, G };
    for (int i = 0; i < 4; ++i) {
        te += 25;
        o = mbox_motion_feed(&early, te, (i & 1) ? rest : light, NULL);
        CHECK(!o.shaken);
    }
    const int16_t moderate[3] = { 0, 6800, G }; // ~0.83 g 侧向摇动
    te += 25;
    o = mbox_motion_feed(&early, te, moderate, NULL);
    CHECK(!o.shaken);
    te += 25;
    o = mbox_motion_feed(&early, te, rest, NULL);
    CHECK(!o.calibrated && o.shaken); // 不因校准未完成或静置期被拦截

    // --- 三轴版未校准时,靠相邻样本跳变也能在 90 ms 内两样本触发 ---
    mbox_motion_t raw;
    int64_t tr = 0;
    mbox_motion_init(&raw, false);
    o = mbox_motion_feed(&raw, tr, rest, NULL);
    // 先用交替 ±500 counts 的小晃动阻止校准完成(不触发摇一摇、也不造成断流)。
    for (int i = 0; i < 5; ++i) {
        tr += 25;
        const int16_t wobble[3] = { (int16_t)((i & 1) ? -500 : 500), 0, G };
        o = mbox_motion_feed(&raw, tr, wobble, NULL);
        CHECK(!o.calibrated && !o.shaken);
    }
    tr = 150;
    const int16_t jerk_a[3] = { 0, 7200, G };
    o = mbox_motion_feed(&raw, tr, jerk_a, NULL);
    CHECK(!o.calibrated && !o.shaken);
    tr += 25;
    o = mbox_motion_feed(&raw, tr, rest, NULL);
    CHECK(!o.calibrated && o.shaken);

    // --- 校准后的 300 ms 静置期内,强摇同样不被拦截 ---
    mbox_motion_t settle;
    int64_t ts = 500;
    mbox_motion_init(&settle, true);
    CHECK(calibrate(&settle, true, &ts, 10));
    ts += 25;
    o = mbox_motion_feed(&settle, ts, rest, gyro_strong);
    CHECK(o.calibrated && o.shaken);

    // --- 空指针防御 ---
    o = mbox_motion_feed(NULL, 0, rest, GYRO_ZERO);
    CHECK(!o.calibrated && !o.shaken);
    o = mbox_motion_feed(&m, 0, NULL, GYRO_ZERO);
    CHECK(!o.calibrated && !o.shaken);
    mbox_motion_init(NULL, false);

    printf("test_mbox_motion: PASS\n");
    return 0;
}
