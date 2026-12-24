// tests/test_mbox_layout.c —— 120x160 像素场景布局契约、文本预算与渲染健全性。
// 逻辑像素放大 2 倍铺满 240x320 屏幕;圆角遮罩 30 px = 15 逻辑像素。
#include <stdio.h>
#include <string.h>

#include "mbox_control.h"
#include "mbox_scene.h"
#include "mbox_songs.h"
#include "mbox_ui.h"

#define CHECK(cond)                                                                  \
    do {                                                                             \
        if (!(cond)) {                                                               \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            return 1;                                                                \
        }                                                                            \
    } while (0)

typedef struct {
    int x, y, w, h;
} rect_t;

// 镜像屏幕圆角:逻辑坐标点是否落在 15 px 圆角安全区内。
static bool point_safe(int x, int y)
{
    if (x < 0 || y < 0 || x >= MBOX_SCENE_W || y >= MBOX_SCENE_H) return false;
    const int r = MBOX_SCENE_CORNER_R;
    int dx = 0, dy = 0;
    if (x < r) dx = r - x;
    else if (x >= MBOX_SCENE_W - r) dx = x - (MBOX_SCENE_W - r - 1);
    if (y < r) dy = r - y;
    else if (y >= MBOX_SCENE_H - r) dy = y - (MBOX_SCENE_H - r - 1);
    if (dx == 0 || dy == 0) return true;
    return dx * dx + dy * dy <= r * r;
}

static bool rect_safe(rect_t r)
{
    if (r.w <= 0 || r.h <= 0) return false;
    return point_safe(r.x, r.y) && point_safe(r.x + r.w - 1, r.y) &&
           point_safe(r.x, r.y + r.h - 1) && point_safe(r.x + r.w - 1, r.y + r.h - 1);
}

static bool overlap(rect_t a, rect_t b)
{
    if (a.x + a.w <= b.x || b.x + b.w <= a.x) return false;
    if (a.y + a.h <= b.y || b.y + b.h <= a.y) return false;
    return true;
}

#define CHECK_RECT(name, r)                                                       \
    do {                                                                          \
        if (!rect_safe(r)) {                                                      \
            fprintf(stderr, "layout: %s {%d,%d,%d,%d} violates safe area\n", name, \
                    (r).x, (r).y, (r).w, (r).h);                                  \
            return 1;                                                             \
        }                                                                         \
    } while (0)

static bool text_fits(const char *s)
{
    return mbox_px_text_width(s) <= MBOX_SCENE_W - 4 &&
           (int)strlen(s) <= MBOX_TEXT_LINE_MAX;
}

int main(void)
{
    // --- 逻辑场景 120x160 ×2 = 240x320;圆角 15 ×2 = 30 ---
    CHECK(MBOX_SCENE_W == 120 && MBOX_SCENE_H == 160);
    CHECK(MBOX_UI_W == 240 && MBOX_UI_H == 320 && MBOX_UI_CORNER_R == 30);
    CHECK(MBOX_UI_W == MBOX_SCENE_W * 2 && MBOX_UI_H == MBOX_SCENE_H * 2);
    CHECK(MBOX_SCENE_CORNER_R * 2 == MBOX_UI_CORNER_R);

    // --- 圆角安全区判定 ---
    CHECK(!point_safe(0, 0));
    CHECK(!point_safe(119, 0));
    CHECK(!point_safe(0, 159));
    CHECK(!point_safe(119, 159));
    CHECK(point_safe(60, 80));
    CHECK(point_safe(15, 15)); // 圆角圆心
    CHECK(point_safe(14, 14)); // 距圆心 sqrt(2) < 15
    CHECK(!point_safe(1, 1));
    CHECK(!point_safe(3, 1));
    CHECK(!point_safe(5, 2));
    CHECK(!point_safe(120, 80));
    CHECK(!point_safe(60, -1));
    CHECK(!point_safe(-1, 80));

    // --- 顶部 HUD:曲序(左)与电量百分比/电池(右),同排不重叠 ---
    const rect_t hud_index = { 9, MBOX_HUD_Y, mbox_px_text_width("8/8"), 7 };
    const rect_t hud_pct = { 95 - mbox_px_text_width("100%"), MBOX_HUD_Y,
                             mbox_px_text_width("100%"), 7 };
    const rect_t hud_batt = { 97, 6, 14, 7 }; // 外框 12 + 电极 2
    CHECK_RECT("hud_index", hud_index);
    CHECK_RECT("hud_pct", hud_pct);
    CHECK_RECT("hud_batt", hud_batt);
    CHECK(!overlap(hud_index, hud_pct));
    CHECK(!overlap(hud_index, hud_batt));
    CHECK(!overlap(hud_pct, hud_batt));
    CHECK(hud_pct.x >= hud_index.x + hud_index.w);

    // --- 标题:所有曲名都能包进最多两行,每行 ≤18 字符且左右留 ≥6 px ---
    for (int i = 0; i < MBOX_SONG_COUNT; ++i) {
        char lines[2][MBOX_TITLE_LINE_MAX + 1];
        const int nl = mbox_px_wrap_title(mbox_songs[i].name, lines);
        CHECK(nl >= 1 && nl <= 2);
        for (int li = 0; li < nl; ++li) {
            CHECK((int)strlen(lines[li]) <= MBOX_TITLE_LINE_MAX);
            CHECK(mbox_px_text_width(lines[li]) <= MBOX_SCENE_W - 12);
        }
    }
    {
        // "We Wish You a" / "Merry Christmas" 恰好两行。
        char lines[2][MBOX_TITLE_LINE_MAX + 1];
        const int nl = mbox_px_wrap_title("We Wish You a Merry Christmas", lines);
        CHECK(nl == 2);
        CHECK(strcmp(lines[0], "We Wish You a") == 0);
        CHECK(strcmp(lines[1], "Merry Christmas") == 0);
        // 超长单词截断到 18 字符,不溢出。
        CHECK(mbox_px_wrap_title("ABCDEFGHIJKLMNOPQRSTUVWXYZ", lines) == 1);
        CHECK((int)strlen(lines[0]) == MBOX_TITLE_LINE_MAX);
        CHECK(mbox_px_wrap_title(NULL, lines) == 0);
        CHECK(mbox_px_wrap_title("", lines) == 0);
    }
    // 单行/双行标题区均落在安全区内(文本最宽 107 px → 左右各 6 px)。
    const rect_t title_single = { 6, MBOX_TITLE_Y_SINGLE, 108, 7 };
    const rect_t title_two = { 6, MBOX_TITLE_Y1, 108, MBOX_TITLE_Y2 + 7 - MBOX_TITLE_Y1 };
    CHECK_RECT("title_single", title_single);
    CHECK_RECT("title_two", title_two);
    CHECK(!overlap(title_single, hud_index));

    // --- 玻璃罩、底座、发条钥匙 ---
    const rect_t dome = { MBOX_DOME_CX - MBOX_DOME_R, MBOX_DOME_CY - MBOX_DOME_R,
                          2 * MBOX_DOME_R + 1, 2 * MBOX_DOME_R + 1 };
    const rect_t glow = { MBOX_DOME_CX - (MBOX_DOME_R + MBOX_DOME_GLOW),
                          MBOX_DOME_CY - (MBOX_DOME_R + MBOX_DOME_GLOW),
                          2 * (MBOX_DOME_R + MBOX_DOME_GLOW) + 1,
                          2 * (MBOX_DOME_R + MBOX_DOME_GLOW) + 1 };
    const rect_t base = { MBOX_BASE_X, MBOX_BASE_Y, MBOX_BASE_W, MBOX_BASE_H };
    const rect_t key = { MBOX_KEY_BOSS_X - 3, MBOX_KEY_CY - 8, 18, 17 };
    CHECK_RECT("glow", glow);
    CHECK_RECT("dome", dome);
    CHECK_RECT("base", base);
    CHECK_RECT("key", key);
    CHECK(!overlap(title_two, glow));
    CHECK(!overlap(base, key) || MBOX_BASE_X + MBOX_BASE_W <= 104);

    // --- 底部状态行与提示行 ---
    const rect_t status = { 0, MBOX_STATUS_Y, MBOX_SCENE_W, 7 };
    // 最长提示 "HOLD UP/DN: THEME" = 101 px,居中于 x=9..110,落在底部圆角内。
    const rect_t hint = { 9, MBOX_HINT_Y, 102, 7 };
    CHECK_RECT("status", status);
    CHECK_RECT("hint", hint);
    CHECK(!overlap(glow, status));
    CHECK(!overlap(base, status));
    CHECK(!overlap(status, hint));
    CHECK(mbox_px_text_width("HOLD OK: RESUME") <= hint.w);
    CHECK(mbox_px_text_width("HOLD UP/DN: THEME") <= hint.w);

    // --- 状态/提示文案均在 19 字符 × 6 px 预算内 ---
    const char *const texts[] = {
        "AUDIO ERROR", "WOUND +1", "PAUSED", "NOW PLAYING",
        "SHAKE OR OK TO WIND", "PRESS OK TO WIND",
        "UP/DN: SONG", "HOLD UP/DN: THEME", "HOLD OK: PAUSE",
        "HOLD OK: RESUME", "OK: WIND +1",
        "HOLD UP/DN: VOL", "VOL 100%",
    };
    for (size_t i = 0; i < sizeof(texts) / sizeof(texts[0]); ++i) CHECK(text_fits(texts[i]));
    // HUD 电量与曲序文本预算。
    CHECK(text_fits("100%"));
    CHECK(mbox_px_text_width("100%") <= 95 - 9); // 左侧曲序最宽 17 px,不与电量重叠
    for (int t = 0; t < MBOX_THEME_COUNT; ++t) {
        char line[32];
        snprintf(line, sizeof(line), "THEME: %s", mbox_themes[t].name);
        CHECK(text_fits(line));
        CHECK((int)strlen(line) <= MBOX_TEXT_LINE_MAX);
        CHECK(mbox_themes[t].name && mbox_themes[t].name[0]);
    }

    // --- 渲染健全性:4 套主题 × 3 种状态,越界写检测 + 非空画面 ---
    uint16_t raw[MBOX_SCENE_W * MBOX_SCENE_H + 8];
    for (int t = 0; t < MBOX_THEME_COUNT; ++t) {
        for (int st = 0; st < 3; ++st) {
            for (size_t i = 0; i < sizeof(raw) / sizeof(raw[0]); ++i) raw[i] = 0xA5A5;
            mbox_scene_t sc;
            mbox_scene_init(&sc, 0x1234u + (uint32_t)t);
            mbox_ui_model_t m = { 0 };
            m.song_title = mbox_songs[4].name;
            m.song_index = 4;
            m.song_count = MBOX_SONG_COUNT;
            m.state = (uint8_t)st;
            m.motion_ready = true;
            m.audio_ok = true;
            m.battery_soc = 87;
            m.theme = (uint8_t)t;
            for (int f = 0; f < 30; ++f) {
                mbox_scene_update(&sc, &m, 33);
                mbox_scene_draw(&sc, &m, raw);
            }
            // 缓冲末尾 8 个哨兵像素必须未被改写。
            for (int k = MBOX_SCENE_W * MBOX_SCENE_H; k < MBOX_SCENE_W * MBOX_SCENE_H + 8; ++k) {
                CHECK(raw[k] == 0xA5A5);
            }
            // 画面必须真正绘制了多种颜色(非全黑/全单色)。
            uint16_t first = raw[0];
            bool varied = false;
            for (int k = 0; k < MBOX_SCENE_W * MBOX_SCENE_H; ++k) {
                if (raw[k] != first) {
                    varied = true;
                    break;
                }
            }
            CHECK(varied);
        }
    }

    // --- 播放时底座机芯窗口内的像素随时间变化(齿轮/滚筒确实在转) ---
    {
        uint16_t f0[MBOX_SCENE_W * MBOX_SCENE_H];
        uint16_t f1[MBOX_SCENE_W * MBOX_SCENE_H];
        mbox_scene_t sc;
        mbox_scene_init(&sc, 7);
        mbox_ui_model_t m = { 0 };
        m.state = 1;
        m.theme = 0;
        m.song_title = "SILENT NIGHT";
        m.song_count = MBOX_SONG_COUNT;
        mbox_scene_update(&sc, &m, 33);
        mbox_scene_draw(&sc, &m, f0);
        for (int i = 0; i < 30; ++i) mbox_scene_update(&sc, &m, 33);
        mbox_scene_draw(&sc, &m, f1);
        bool changed = false;
        for (int y = 105; y <= 115 && !changed; ++y) {
            for (int x = 30; x <= 79; ++x) {
                if (f0[y * MBOX_SCENE_W + x] != f1[y * MBOX_SCENE_W + x]) {
                    changed = true;
                    break;
                }
            }
        }
        CHECK(changed);
    }

    // --- 参考礼物映射:6 首歌覆盖 7 件新增参考礼物,且索引合法 ---
    {
        bool seen[MBOX_ORN_COUNT] = { 0 };
        for (int i = 0; i < MBOX_SONG_COUNT; ++i) {
            uint8_t a = 0, b = 0;
            mbox_scene_ornaments_for_song((uint8_t)i, &a, &b);
            CHECK(a < MBOX_ORN_COUNT && b < MBOX_ORN_COUNT);
            CHECK(a != b);
            seen[a] = true;
            seen[b] = true;
            // 越界曲序回落到第 0 首的映射。
            uint8_t ra = 255, rb = 255;
            mbox_scene_ornaments_for_song(200, &ra, &rb);
            uint8_t a0 = 0, b0 = 0;
            mbox_scene_ornaments_for_song(0, &a0, &b0);
            CHECK(ra == a0 && rb == b0);
        }
        const uint8_t gifts[] = {
            MBOX_ORN_STOCKING, MBOX_ORN_GINGERBREAD, MBOX_ORN_CANDY_CANE,
            MBOX_ORN_MITTENS, MBOX_ORN_SLEIGH, MBOX_ORN_SANTA, MBOX_ORN_COCOA,
        };
        for (size_t i = 0; i < sizeof(gifts) / sizeof(gifts[0]); ++i) CHECK(seen[gifts[i]]);
    }
    // --- 6 首曲目 × 4 套主题渲染健全性(礼物精灵全量绘制,越界写检测) ---
    for (int s = 0; s < MBOX_SONG_COUNT; ++s) {
        for (int t = 0; t < MBOX_THEME_COUNT; ++t) {
            uint16_t raw[MBOX_SCENE_W * MBOX_SCENE_H + 4];
            for (size_t i = 0; i < sizeof(raw) / sizeof(raw[0]); ++i) raw[i] = 0x5A5A;
            mbox_scene_t sc;
            mbox_scene_init(&sc, 17u + (uint32_t)s);
            mbox_ui_model_t m = { 0 };
            m.song_title = mbox_songs[s].name;
            m.song_index = (uint8_t)s;
            m.song_count = MBOX_SONG_COUNT;
            m.state = MBOX_ST_PLAYING;
            m.theme = (uint8_t)t;
            m.audio_ok = true;
            m.battery_soc = 50;
            for (int f = 0; f < 6; ++f) {
                mbox_scene_update(&sc, &m, 33);
                mbox_scene_draw(&sc, &m, raw);
            }
            for (int k = 0; k < 4; ++k) CHECK(raw[MBOX_SCENE_W * MBOX_SCENE_H + k] == 0x5A5A);
            CHECK(raw[80 * MBOX_SCENE_W + 60] != 0); // 中央画面非空
        }
    }

    // --- 每个球体:圣诞树固定居中,礼物绕树公转,任何曲目/主题都不缺少 ---
    {
        CHECK(MBOX_TREE_CX == MBOX_DOME_CX);
        CHECK(MBOX_TREE_CX == 60);
        for (int i = 0; i < MBOX_GIFT_COUNT; ++i) {
            int x0 = 0, y0 = 0, d0 = 0, x1 = 0, y1 = 0, d1 = 0;
            mbox_scene_gift_pos((uint8_t)i, 0, &x0, &y0, &d0);
            // 72 ms 为一步,走 16 步(90°)后位置应旋转到下一件礼物处。
            mbox_scene_gift_pos((uint8_t)i, 72u * 16u, &x1, &y1, &d1);
            CHECK(x0 >= 38 && x0 <= 82 && y0 >= 82 && y0 <= 96);
            const int dx = x0 - MBOX_TREE_CX;
            const int dy = y0 - MBOX_DOME_CY;
            CHECK(dx * dx + dy * dy < (MBOX_DOME_R - 3) * (MBOX_DOME_R - 3)); // 公转轨道在球罩裁剪圆内
            CHECK(x0 != x1 || y0 != y1);
            // 4 件礼物起始角度均分,不重合。
            for (int j = i + 1; j < MBOX_GIFT_COUNT; ++j) {
                int xj = 0, yj = 0, dj = 0;
                mbox_scene_gift_pos((uint8_t)j, 0, &xj, &yj, &dj);
                CHECK(xj != x0 || yj != y0);
            }
            (void)d0;
            (void)d1;
        }
        for (int sng = 0; sng < MBOX_SONG_COUNT; ++sng) {
            bool has_gift = false;
            for (int k = 0; k < MBOX_GIFT_COUNT; ++k) {
                const uint8_t kind = mbox_scene_gift_kind((uint8_t)sng, (uint8_t)k);
                CHECK(kind < MBOX_ORN_COUNT);
                CHECK(kind != MBOX_ORN_TREE); // 树只在中央,不参与公转
                if (kind == MBOX_ORN_GIFT) has_gift = true;
            }
            CHECK(has_gift);
        }
        // 4 套主题、任意曲目:球罩中央区域都稳定画出了绿色圣诞树。
        for (int t = 0; t < MBOX_THEME_COUNT; ++t) {
            for (int sng = 0; sng < MBOX_SONG_COUNT; ++sng) {
                uint16_t fb[MBOX_SCENE_W * MBOX_SCENE_H];
                mbox_scene_t sc;
                mbox_scene_init(&sc, 5u + (uint32_t)sng);
                mbox_ui_model_t m = { 0 };
                m.song_title = mbox_songs[sng].name;
                m.song_index = (uint8_t)sng;
                m.song_count = MBOX_SONG_COUNT;
                m.state = MBOX_ST_IDLE;
                m.theme = (uint8_t)t;
                mbox_scene_update(&sc, &m, 33);
                mbox_scene_draw(&sc, &m, fb);
                // 圣诞树是球罩主体:中央区域应有大片树身,纵向覆盖球罩中上部到雪堆。
                int green = 0, miny = 200, maxy = 0, minx = 200, maxx = 0;
                for (int y = 50; y <= 96; ++y) {
                    for (int x = 43; x <= 77; ++x) {
                        const uint16_t c = fb[y * MBOX_SCENE_W + x];
                        if (c == mbox_themes[t].pal[12] || c == mbox_themes[t].pal[13]) {
                            green++;
                            if (y < miny) miny = y;
                            if (y > maxy) maxy = y;
                            if (x < minx) minx = x;
                            if (x > maxx) maxx = x;
                        }
                    }
                }
                CHECK(green >= 420);          // 树身占球罩内面积主体,不是小挂件
                CHECK(miny <= 60);            // 树冠伸到球罩上半部
                CHECK(maxy >= 93);            // 树身一直落到雪堆上方
                CHECK(maxx - minx >= 28);     // 树冠宽度足够主导画面
                // 树顶必须是五角星:中部有横向星臂,底部两脚之间留缺口。
                int star_arm = 0, star_l = 999, star_r = -1;
                for (int x = 55; x <= 65; ++x) {
                    const uint16_t c = fb[53 * MBOX_SCENE_W + x];
                    if (c == mbox_themes[t].pal[9] || c == mbox_themes[t].pal[10]) {
                        star_arm++;
                        if (x < star_l) star_l = x;
                        if (x > star_r) star_r = x;
                    }
                }
                CHECK(star_arm >= 6 && star_arm <= 10); // y=53 横臂约 9 px(允许雪花遮住个别像素)
                int sym = star_l + star_r - 2 * MBOX_TREE_CX;
                if (sym < 0) sym = -sym;
                CHECK(sym <= 2);              // 横臂左右对称,右边不能缺一块
                CHECK(star_l <= 57 && star_r >= 63);
                const uint16_t star_mid = fb[56 * MBOX_SCENE_W + 60];
                CHECK(star_mid != mbox_themes[t].pal[9] &&
                      star_mid != mbox_themes[t].pal[10]); // y=56 两脚间仍有缺口
                // 树尖从 y=57 起顶进星脚之间,星与树之间不留空洞。
                const uint16_t tip = fb[57 * MBOX_SCENE_W + 60];
                CHECK(tip == mbox_themes[t].pal[12] || tip == mbox_themes[t].pal[13]);
            }
        }
    }

    // --- 发条把手只在"上发条"的 600 ms 反馈内转动;普通播放时保持正向 ---
    {
        uint16_t k0[MBOX_SCENE_W * MBOX_SCENE_H];
        uint16_t k1[MBOX_SCENE_W * MBOX_SCENE_H];
        mbox_scene_t sc;
        mbox_scene_init(&sc, 31);
        mbox_ui_model_t m = { 0 };
        m.song_title = "SILENT NIGHT";
        m.song_count = MBOX_SONG_COUNT;
        m.theme = 0;
        m.state = MBOX_ST_PLAYING;
        for (int i = 0; i < 20; ++i) mbox_scene_update(&sc, &m, 33);
        mbox_scene_draw(&sc, &m, k0);
        for (int i = 0; i < 15; ++i) mbox_scene_update(&sc, &m, 33); // 再播放 495 ms
        mbox_scene_draw(&sc, &m, k1);
        bool key_changed = false;
        for (int y = 101; y <= 118 && !key_changed; ++y) {
            for (int x = 103; x <= 114; ++x) {
                if (k0[y * MBOX_SCENE_W + x] != k1[y * MBOX_SCENE_W + x]) {
                    key_changed = true;
                    break;
                }
            }
        }
        CHECK(!key_changed); // 没上发条时把手完全静止

        mbox_scene_flash_wind(&sc);
        mbox_scene_update(&sc, &m, 100);
        mbox_scene_update(&sc, &m, 50); // 转到 90° 附近:压成 1 px 竖边
        CHECK(sc.flash_ms == 450);
        mbox_scene_draw(&sc, &m, k1);
        key_changed = false;
        for (int y = 101; y <= 118 && !key_changed; ++y) {
            for (int x = 103; x <= 114; ++x) {
                if (k0[y * MBOX_SCENE_W + x] != k1[y * MBOX_SCENE_W + x]) {
                    key_changed = true;
                    break;
                }
            }
        }
        CHECK(key_changed); // 上发条时把手确实转动
    }

    // --- 暂停冻结环境动画;播放推进机芯动画;上发条闪光会衰减 ---
    {
        mbox_scene_t sc;
        mbox_scene_init(&sc, 99);
        mbox_ui_model_t m = { 0 };
        m.state = 1;
        m.theme = 0;
        mbox_scene_update(&sc, &m, 500);
        m.state = 2;
        const int32_t x_before = sc.snow.flakes[0].x_q8;
        const int32_t y_before = sc.snow.flakes[0].y_q8;
        const uint32_t anim_before = sc.anim_ms;
        mbox_scene_update(&sc, &m, 1000);
        CHECK(sc.snow.flakes[0].x_q8 == x_before && sc.snow.flakes[0].y_q8 == y_before);
        CHECK(sc.anim_ms == anim_before); // 暂停时挂饰/钥匙定格
        mbox_scene_flash_wind(&sc);
        CHECK(sc.flash_ms > 0);
        mbox_scene_update(&sc, &m, 100);
        CHECK(sc.flash_ms == 500);
    }

    printf("test_mbox_layout: PASS\n");
    return 0;
}
