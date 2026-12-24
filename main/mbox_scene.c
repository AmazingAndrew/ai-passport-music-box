// main/mbox_scene.c —— 120x160 冬季八音盒像素场景。
#include "mbox_scene.h"

#include <stdlib.h>
#include <string.h>

#include "mbox_control.h"
#include "mbox_songs.h"

#define RGB(r, g, b) \
    ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))

// 调色板槽位语义:
// 0 深黑腔体 / 1 天空顶 / 2 天空中 / 3 天空底 / 4 雪白(标题、雪花)
// 5 冷银钢与次要文字、玻璃轮廓 / 6 深漆与阴影 / 7 中色/木纹 / 8 亮面
// 9 黄铜金 / 10 高亮金与火光 / 11 暖红 / 12 圣诞绿(主题强调色)
// 13 深绿 / 14 奶油白(搪瓷顶板) / 15 暖橙(姜饼、蜡泪)
const mbox_theme_t mbox_themes[MBOX_THEME_COUNT] = {
    {
        .name = "SILENT NIGHT",
        .pal = {
            0x0000, // pal[0] 占位(精灵 0/. 为透明)
                        RGB(6, 11, 30), RGB(14, 24, 54), RGB(27, 39, 72), RGB(247, 250, 255),
            RGB(143, 163, 204), RGB(42, 22, 12), RGB(92, 50, 26), RGB(168, 100, 44),
            RGB(232, 169, 78), RGB(255, 227, 154), RGB(216, 69, 60), RGB(46, 156, 99),
            RGB(21, 91, 58), RGB(244, 227, 190), RGB(240, 180, 90),
        },
        .base_style = MBOX_BASE_WOOD,
        .sky_fx = 0,
    },
    {
        .name = "CANDY CANE",
        .pal = {
            0x0000, // pal[0] 占位(精灵 0/. 为透明)
                        RGB(26, 7, 16), RGB(58, 13, 27), RGB(90, 22, 38), RGB(255, 247, 236),
            RGB(206, 196, 202), RGB(74, 12, 20), RGB(142, 27, 42), RGB(201, 58, 72),
            RGB(244, 199, 102), RGB(255, 233, 174), RGB(226, 58, 69), RGB(58, 168, 107),
            RGB(23, 96, 60), RGB(255, 240, 216), RGB(255, 196, 106),
        },
        .base_style = MBOX_BASE_CANDY,
        .sky_fx = 0,
    },
    {
        .name = "FIRESIDE",
        .pal = {
            0x0000, // pal[0] 占位(精灵 0/. 为透明)
                        RGB(18, 10, 6), RGB(42, 20, 10), RGB(69, 33, 18), RGB(255, 235, 210),
            RGB(198, 184, 168), RGB(46, 21, 11), RGB(107, 52, 24), RGB(168, 94, 43),
            RGB(224, 163, 76), RGB(255, 208, 120), RGB(196, 58, 42), RGB(63, 138, 79),
            RGB(30, 75, 43), RGB(245, 222, 179), RGB(217, 138, 58),
        },
        .base_style = MBOX_BASE_HEARTH,
        .sky_fx = 2,
    },
    {
        .name = "AURORA",
        .pal = {
            0x0000, // pal[0] 占位(精灵 0/. 为透明)
                        RGB(4, 18, 29), RGB(11, 39, 53), RGB(18, 59, 74), RGB(239, 253, 255),
            RGB(143, 184, 201), RGB(13, 38, 56), RGB(30, 74, 99), RGB(62, 126, 158),
            RGB(191, 230, 242), RGB(233, 255, 255), RGB(166, 123, 255), RGB(69, 214, 176),
            RGB(28, 110, 116), RGB(232, 247, 250), RGB(255, 180, 90),
        },
        .base_style = MBOX_BASE_ICE,
        .sky_fx = 1,
    },
};

// 注意:上面调色板每项是 16 个颜色,但 .pal[0] 故意留作暗部/背景色,
// 精灵中的 '.' 才表示透明(不读取 pal[0])。索引 1..15 按语义使用。

static const int16_t SIN64[64] = {
    0,      1606,   3196,   4756,   6270,   7723,   9102,   10394,  11585,  12665,  13623,
    14449,  15137,  15679,  16069,  16305,  16384,  16305,  16069,  15679,  15137,  14449,
    13623,  12665,  11585,  10394,  9102,   7723,   6270,   4756,   3196,   1606,   0,
    -1606,  -3196,  -4756,  -6270,  -7723,  -9102,  -10394, -11585, -12665, -13623, -14449,
    -15137, -15679, -16069, -16305, -16384, -16305, -16069, -15679, -15137, -14449, -13623,
    -12665, -11585, -10394, -9102,  -7723,  -6270,  -4756,  -3196,  -1606,
};

static const uint8_t BAYER4[4][4] = {
    { 0, 8, 2, 10 },
    { 12, 4, 14, 6 },
    { 3, 11, 1, 9 },
    { 15, 7, 13, 5 },
};

// 5x7 像素字体(列宽 5,列间距 1;每行低 5 位有效,bit4 为最左列)。
static const uint8_t FONT5X7[128][7] = {
    ['A'] = { 0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 },
    ['B'] = { 0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E },
    ['C'] = { 0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E },
    ['D'] = { 0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E },
    ['E'] = { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F },
    ['F'] = { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10 },
    ['G'] = { 0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F },
    ['H'] = { 0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 },
    ['I'] = { 0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E },
    ['J'] = { 0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C },
    ['K'] = { 0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11 },
    ['L'] = { 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F },
    ['M'] = { 0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11 },
    ['N'] = { 0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11 },
    ['O'] = { 0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E },
    ['P'] = { 0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10 },
    ['Q'] = { 0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D },
    ['R'] = { 0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11 },
    ['S'] = { 0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E },
    ['T'] = { 0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04 },
    ['U'] = { 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E },
    ['V'] = { 0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04 },
    ['W'] = { 0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11 },
    ['X'] = { 0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11 },
    ['Y'] = { 0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04 },
    ['Z'] = { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F },
    ['0'] = { 0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E },
    ['1'] = { 0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E },
    ['2'] = { 0x0E, 0x11, 0x01, 0x06, 0x08, 0x10, 0x1F },
    ['3'] = { 0x1E, 0x01, 0x01, 0x0E, 0x01, 0x01, 0x1E },
    ['4'] = { 0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02 },
    ['5'] = { 0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E },
    ['6'] = { 0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E },
    ['7'] = { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08 },
    ['8'] = { 0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E },
    ['9'] = { 0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C },
    [':'] = { 0x00, 0x04, 0x04, 0x00, 0x04, 0x04, 0x00 },
    ['/'] = { 0x01, 0x02, 0x02, 0x04, 0x08, 0x08, 0x10 },
    ['%'] = { 0x19, 0x1A, 0x02, 0x04, 0x08, 0x0B, 0x13 },
    ['-'] = { 0x00, 0x00, 0x00, 0x0E, 0x00, 0x00, 0x00 },
    ['+'] = { 0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00 },
    ['.'] = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x06, 0x06 },
    ['!'] = { 0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04 },
};

typedef struct {
    uint16_t *fb;
    bool clip;
    int clip_cx, clip_cy, clip_r2;
} cv_t;

static inline void px(cv_t *cv, int x, int y, uint16_t color)
{
    if ((unsigned)x >= MBOX_SCENE_W || (unsigned)y >= MBOX_SCENE_H) return;
    if (cv->clip) {
        const int dx = x - cv->clip_cx;
        const int dy = y - cv->clip_cy;
        if (dx * dx + dy * dy > cv->clip_r2) return;
    }
    cv->fb[y * MBOX_SCENE_W + x] = color;
}

static inline void px_raw(uint16_t *fb, int x, int y, uint16_t color)
{
    if ((unsigned)x >= MBOX_SCENE_W || (unsigned)y >= MBOX_SCENE_H) return;
    fb[y * MBOX_SCENE_W + x] = color;
}

static inline void px_dither(cv_t *cv, int x, int y, uint16_t color, int cov)
{
    // cov: 0..16 的覆盖率
    if ((unsigned)x >= MBOX_SCENE_W || (unsigned)y >= MBOX_SCENE_H) return;
    if (BAYER4[y & 3][x & 3] >= cov) return;
    if (cv->clip) {
        const int dx = x - cv->clip_cx;
        const int dy = y - cv->clip_cy;
        if (dx * dx + dy * dy > cv->clip_r2) return;
    }
    cv->fb[y * MBOX_SCENE_W + x] = color;
}

static int isqrt_int(int v)
{
    if (v <= 0) return 0;
    int x = 0;
    while ((x + 1) * (x + 1) <= v) x++;
    return x;
}

static void fill_circle(cv_t *cv, int cx, int cy, int r, uint16_t color)
{
    const int r2 = r * r;
    for (int y = cy - r; y <= cy + r; ++y) {
        const int dy = y - cy;
        const int dx = isqrt_int(r2 - dy * dy);
        for (int x = cx - dx; x <= cx + dx; ++x) px(cv, x, y, color);
    }
}

static void fill_rect(cv_t *cv, int x0, int y0, int w, int h, uint16_t color)
{
    for (int y = y0; y < y0 + h; ++y)
        for (int x = x0; x < x0 + w; ++x) px(cv, x, y, color);
}

// ---------------------------------------------------------------------------
// 像素字体
// ---------------------------------------------------------------------------

static const uint8_t *glyph_for(char ch)
{
    unsigned char c = (unsigned char)ch;
    if (c >= 'a' && c <= 'z') c = (unsigned char)(c - 'a' + 'A');
    if (c >= 128) c = ' ';
    return FONT5X7[c];
}

int mbox_px_text_width(const char *text)
{
    if (!text || !*text) return 0;
    int n = (int)strlen(text);
    return n * 6 - 1;
}

static void text_draw_raw(uint16_t *fb, int x, int y, const char *text, uint16_t color)
{
    if (!text) return;
    for (int i = 0; text[i]; ++i) {
        const uint8_t *g = glyph_for(text[i]);
        const int gx = x + i * 6;
        for (int row = 0; row < 7; ++row) {
            const uint8_t bits = g[row];
            for (int col = 0; col < 5; ++col) {
                if (bits & (1u << (4 - col))) px_raw(fb, gx + col, y + row, color);
            }
        }
    }
}

static void text_draw_center(uint16_t *fb, int y, const char *text, uint16_t color, uint16_t shadow)
{
    const int w = mbox_px_text_width(text);
    const int x = (MBOX_SCENE_W - w) / 2;
    if (shadow) text_draw_raw(fb, x + 1, y + 1, text, shadow);
    text_draw_raw(fb, x, y, text, color);
}

int mbox_px_wrap_title(const char *title, char lines[2][MBOX_TITLE_LINE_MAX + 1])
{
    lines[0][0] = 0;
    lines[1][0] = 0;
    if (!title) return 0;
    int line = 0;
    int len = 0;
    const char *p = title;
    while (*p) {
        while (*p == ' ') p++;
        if (!*p) break;
        const char *wstart = p;
        while (*p && *p != ' ') p++;
        int wlen = (int)(p - wstart);
        if (wlen > MBOX_TITLE_LINE_MAX) wlen = MBOX_TITLE_LINE_MAX;
        if (len > 0 && len + 1 + wlen > MBOX_TITLE_LINE_MAX) {
            if (line == 1) break; // 只允许两行;超出部分截断
            line = 1;
            len = 0;
        }
        int copy = wlen;
        if (len + 1 + copy > MBOX_TITLE_LINE_MAX) copy = MBOX_TITLE_LINE_MAX - len;
        if (copy > 0) {
            if (len > 0) lines[line][len++] = ' ';
            for (int i = 0; i < copy; ++i) lines[line][len++] = wstart[i];
        }
        lines[line][len] = 0;
    }
    if (line == 0 && lines[0][0] == 0) return 0;
    return line + 1;
}

// ---------------------------------------------------------------------------
// 精灵
// ---------------------------------------------------------------------------

typedef struct {
    int w, h;
    const char *const *rows;
} sprite_t;

#define SPRITE_ROWS(name) static const char *const name##_rows[] =

SPRITE_ROWS(tree) {
    ".................9.................",
    ".................A.................",
    "................9A9................",
    ".............9AAAAAAA9.............",
    "..............9AAAAA9..............",
    "...............9AAA9...............",
    "...............9A.A9...............",
    "..............9ACDDA9..............",
    "..............9CCCCD9..............",
    "..............CCCCDDD..............",
    ".............CCBCCCADD.............",
    "............CCCCCCDDDDD............",
    "...........CCACCCBCDDADD...........",
    "..........CCCCCCCCCDDDDDD..........",
    ".........CCCBCCCCECCDDBDDD.........",
    "........CCCCCCCCCCCDDDDDDDD........",
    "...........CCACCCBCDDADD...........",
    "...........CCCCCCCDDDDDD...........",
    "..........CCECCCCBCCDDADD..........",
    ".........CCCCCCCCCCDDDDDDD.........",
    "........CCACCCBCCCCADDDBDDD........",
    ".......CCCCCCCCCCCCDDDDDDDDD.......",
    "......CCCBCCCCACCCECDDDBDDDDD......",
    ".....CCCCCCCCCCCCCCCDDDDDDDDDD.....",
    "....CCACCCCBCCCCACCCCEDDDDBDDDD....",
    "........CCCBCCCCCACDDDDBDDD........",
    "........CCCCCCCCCCCCDDDDDDD........",
    ".......CCCACCCCBCCCDADDDDEDD.......",
    "......CCCCCCCCCCCCCCDDDDDDDDD......",
    ".....CCBCCCCACCCCBCCDDADDDDBDD.....",
    "....CCCCCCCCCCCCCCCCCDDDDDDDDDD....",
    "...CCCACCCCBCCCCECCCDADDDDDBDDDD...",
    "..CCCCCCCCCCCCCCCCCCCDDDDDDDDDDDD..",
    ".CCBCCCCACCCCBCCCCECDDDADDDDDBDDDD.",
    ".....CCCACCCCCBCCCCCCADDDDBDDD.....",
    ".......CCCCCCCCCCCCDDDDDDDDD.......",
    "......CCECCCCBCCCCACDDDDBDDDD......",
    ".....CCCCCCCCCCCCCCCDDDDDDDDDD.....",
    "....CCACCCCBCCCCACCCCDEDDDDBDDD....",
    "...CCCCCCCCCCCCCCCCCDDDDDDDDDDDD...",
    "..CCCBCCCCACCCCBCCCCCADDDDDBDDDDD..",
    ".CCCCCCCCCCCCCCCCCCCDDDDDDDDDDDDDD.",
    "CCACCCCBCCCCECCCCACCCCDBDDDDDADDDDD",
    "...CCCBCCCCCACCCCCECDDDDDBDDDDDD...",
    "................676................",
    "................676................",
    "................676................",
};
SPRITE_ROWS(mini_gift_red) {
    "..9.9..",
    ".9A9A9.",
    "..9.9..",
    ".BBBBB.",
    ".BBBBB.",
    ".99999.",
    ".B9B9B.",
    ".BBBBB.",
};
SPRITE_ROWS(mini_gift_green) {
    "..9.9..",
    ".9A9A9.",
    "..9.9..",
    ".CCCCC.",
    ".CCCCC.",
    ".99999.",
    ".C9C9C.",
    ".CCCCC.",
};
SPRITE_ROWS(mini_reindeer) {
    "9.....9",
    ".9...9.",
    "..666..",
    ".6E6E6.",
    ".66666.",
    ".66666.",
    "..6.6..",
    "..6.6..",
};
SPRITE_ROWS(mini_snowman) {
    "...666...",
    "..66666..",
    "...444...",
    "..44444..",
    ".4444444.",
    ".4464644.",
    ".4444444.",
    "..6...6..",
};
SPRITE_ROWS(mini_candle) {
    "...B...",
    "..BAB..",
    "...9...",
    "..EEE..",
    "..EEE..",
    "..EEE..",
    ".99999.",
    ".66666.",
};
SPRITE_ROWS(mini_wreath) {
    "..CDDDC..",
    ".CD...DC.",
    "CD.....DC",
    "CD..9..DC",
    "CD.....DC",
    ".CD...DC.",
    "..CDDDC..",
    "...B.B...",
};
SPRITE_ROWS(mini_crystal) {
    "...C...",
    "C..C..C",
    ".C.C.C.",
    "..C9C..",
    "..A9A..",
    ".C.C.C.",
    "C..C..C",
    "...C...",
};
SPRITE_ROWS(mini_penguin) {
    "..666..",
    ".66666.",
    ".64646.",
    ".66666.",
    "..444..",
    ".66446.",
    ".66446.",
    "..6.6..",
};
SPRITE_ROWS(mini_stocking) {
    "..444..",
    ".44444.",
    ".66666.",
    ".6BBB6.",
    ".6BAB6.",
    ".6BBB6.",
    "6BBBBB6",
    ".66666.",
};
SPRITE_ROWS(mini_gingerbread) {
    "..666..",
    ".FFFFF.",
    ".F6F6F.",
    ".FFFFF.",
    "..FFF..",
    "6FFFFF6",
    ".F.B.F.",
    ".6.F.6.",
};
SPRITE_ROWS(mini_candy_cane) {
    ".666.",
    "6BBB6",
    "6B4B6",
    "6BB6.",
    ".6B6.",
    ".6B6.",
    ".6B6.",
    ".666.",
};
SPRITE_ROWS(mini_mittens) {
    "..66666..",
    ".6BBBBB6.",
    ".6BB4BB6.",
    ".6B4B4B6.",
    ".6BB4BB6.",
    ".66BBB66.",
    "..EEEEE..",
    "..EEEEE..",
};
SPRITE_ROWS(mini_sleigh) {
    ".....666.",
    "....6BB6.",
    "..666BB6.",
    ".6BBBBBB6",
    "6BBBBBBB6",
    "6A9999996",
    "666666666",
    "...66.66.",
};
SPRITE_ROWS(mini_santa) {
    "..444..",
    ".BBBBB.",
    ".BBBBB.",
    ".44444.",
    "..E6E..",
    ".44444.",
    ".B999B.",
    ".6.6.6.",
};
SPRITE_ROWS(mini_cocoa) {
    "..4.4..",
    ".4...4.",
    ".66666.",
    ".6EEE6.",
    ".6BBB6.",
    ".6B4B6.",
    ".6BBB6.",
    "..666..",
};
SPRITE_ROWS(reindeer) {
    "..9.......9..",
    "..99.....99..",
    "...99...99...",
    "....9...9....",
    "....FFFFF....",
    "...FEEEEEF...",
    "..FEEEEEEEF..",
    ".FEEFFBFFEEF.",
    ".FEEEEEEEEEF.",
    "..FEEEEEEEF..",
    "...6.6.6.6...",
    "...6.6.6.6...",
    "..66.66.66...",
};
SPRITE_ROWS(gift) {
    "....9.9....",
    "...9A9A9...",
    "....9.9....",
    ".BBBBBBBBB.",
    ".BBBBBBBBB.",
    ".999999999.",
    ".BEBB9BBBB.",
    ".BEBB9BBBB.",
    ".BEBB9BEBB.",
    ".BEBBBBEBB.",
};
SPRITE_ROWS(snowman) {
    "..BBBBB..",
    "..BBBBB..",
    ".BBBBBBB.",
    "..44444..",
    "..64646..",
    "..44F44..",
    "..44444..",
    ".4444444.",
    ".4464644.",
    ".4444444.",
    ".4444444.",
    "..44444..",
    "..6...6..",
};
SPRITE_ROWS(candle) {
    "....B...",
    "...BAB..",
    "..BAAB..",
    "...BB...",
    "...99...",
    "..E44E..",
    "..E44E..",
    "..E44E..",
    "..E44E..",
    "..E44E..",
    "..E44E..",
    "..E44E..",
    "..E44E..",
    "..E44E..",
    ".999999.",
    ".666666.",
};
SPRITE_ROWS(wreath) {
    "...CDCDCDC...",
    "..CDDDDDDDC..",
    ".CDDC.9.CDDC.",
    ".CDD.....DDC.",
    "CDDD..9..DDDC",
    "CDD.......DDC",
    "CDDD.....DDDC",
    ".CDD.....DDC.",
    ".CDDD.BB.DDDC",
    "..CDD.BB.DDC.",
    "...CDDDCDC...",
    "....BBBBB....",
};
SPRITE_ROWS(crystal) {
    "......C......",
    "..C...C...C..",
    "...C..C..C...",
    "....C.C.C....",
    ".....9A9.....",
    "...C4.9.4C...",
    "C44499A99444C",
    "...C4.9.4C...",
    ".....9A9.....",
    "....C.C.C....",
    "...C..C..C...",
    "..C...C...C..",
    "......C......",
};
SPRITE_ROWS(penguin) {
    "...666...",
    "..66666..",
    "..64646..",
    "..66666..",
    "...FFF...",
    ".6666666.",
    ".6644466.",
    ".6644466.",
    ".6644466.",
    ".6644466.",
    "..66466..",
    "..66.66..",
    "..FF.FF..",
};
SPRITE_ROWS(stocking) {
    "...EEEEE...",
    "..EEEEEEE..",
    "..6666666..",
    "..6BBBBB6..",
    "..6BBABB6..",
    "..6BBBBB6..",
    "..6BBBBB6..",
    "..6BBCBB6..",
    "..6BBBBB6..",
    ".6BBBBBBB6.",
    "6BBB4BBBBB6",
    ".666666666.",
};
SPRITE_ROWS(gingerbread) {
    "....666....",
    "...FFFFF...",
    "..FFFFFFF..",
    "..FF6F6FF..",
    "..FFFFFFF..",
    "..FF444FF..",
    "...FFFFF...",
    "..6FFFFF6..",
    ".FFFFBFFFF.",
    ".FFFFBFFFF.",
    "..FFFBFFF..",
    "..FFFFFFF..",
    "...6F.F6...",
};
SPRITE_ROWS(candy_cane) {
    "...6666..",
    "..6BBBB6.",
    ".6BB4BB6.",
    ".6B4BB6..",
    ".6BBB66..",
    "..666B6..",
    "...6BB6..",
    "...6BB6..",
    "...6BB6..",
    "...6B46..",
    "...6BB6..",
    "...6B46..",
    "...6BB6..",
    "...6BB6..",
    "...6666..",
};
SPRITE_ROWS(mittens) {
    "...66666...",
    "..6BBBBB6..",
    "..6BBBBB6..",
    "..6BB4BB6..",
    "..6B4B4B6..",
    "..6BB4BB6..",
    "..6BBBBB6..",
    ".66BBBBB66.",
    ".666666666.",
    "..EEEEEEE..",
    "..EEEEEEE..",
    "...EEEEE...",
};
SPRITE_ROWS(sleigh) {
    "..........666..",
    ".........6BB6..",
    ".........6BB6..",
    "....666666BB6..",
    "...6BBBBBBBB6..",
    "..6BBBBBBBBBB6.",
    "..6BBBBBBBBBB6.",
    "..6A9999999996.",
    "..666666666666.",
    "..6............",
    ".6AA9999999999.",
    "..6666666666666",
    "...6..........6",
};
SPRITE_ROWS(santa) {
    "....444....",
    "...BBBBB...",
    "..BBBBBBB..",
    "..BBBBBBB..",
    ".444444444.",
    "...E6E6E...",
    "...EEEEE...",
    "..4444444..",
    ".444444444.",
    ".444464444.",
    "..4444444..",
    "..BBBBBBB..",
    "..BA999AB..",
    "..BBBBBBB..",
    "..BBB.BBB..",
    "..666.666..",
};
SPRITE_ROWS(cocoa) {
    "..4...4....",
    "...4...4...",
    "..4...4....",
    ".666666666.",
    ".6EEEEEEE6.",
    ".6BBBBBBB6.",
    ".6BBBBBBB6.",
    ".6BBFCFBB6.",
    ".6BBFCFBB6.",
    ".6BBFCFBB6.",
    ".6BBBBBBB6.",
    ".6EEEEEEE6.",
    "..6666666..",
    "...66666...",
};
SPRITE_ROWS(note) {
    "..9.",
    "..9.",
    "..9.",
    "..9.",
    ".99.",
    "999.",
    "99..",
};

static const sprite_t sprites[] = {
    [MBOX_ORN_TREE] = { 35, 47, tree_rows },
    [MBOX_ORN_REINDEER] = { 13, 13, reindeer_rows },
    [MBOX_ORN_GIFT] = { 11, 10, gift_rows },
    [MBOX_ORN_SNOWMAN] = { 9, 13, snowman_rows },
    [MBOX_ORN_CANDLE] = { 8, 16, candle_rows },
    [MBOX_ORN_WREATH] = { 13, 12, wreath_rows },
    [MBOX_ORN_CRYSTAL] = { 13, 13, crystal_rows },
    [MBOX_ORN_PENGUIN] = { 9, 13, penguin_rows },
    [MBOX_ORN_STOCKING] = { 11, 12, stocking_rows },
    [MBOX_ORN_GINGERBREAD] = { 11, 13, gingerbread_rows },
    [MBOX_ORN_CANDY_CANE] = { 9, 15, candy_cane_rows },
    [MBOX_ORN_MITTENS] = { 11, 12, mittens_rows },
    [MBOX_ORN_SLEIGH] = { 15, 13, sleigh_rows },
    [MBOX_ORN_SANTA] = { 11, 16, santa_rows },
    [MBOX_ORN_COCOA] = { 11, 14, cocoa_rows },
};

// 绕树礼物使用缩小版精灵(<=9x8):圣诞树是罩内主体,礼物只作点缀。
static const sprite_t mini_sprites[] = {
    [MBOX_ORN_TREE] = { 7, 8, mini_gift_red_rows },
    [MBOX_ORN_REINDEER] = { 7, 8, mini_reindeer_rows },
    [MBOX_ORN_GIFT] = { 7, 8, mini_gift_red_rows },
    [MBOX_ORN_SNOWMAN] = { 9, 8, mini_snowman_rows },
    [MBOX_ORN_CANDLE] = { 7, 8, mini_candle_rows },
    [MBOX_ORN_WREATH] = { 9, 8, mini_wreath_rows },
    [MBOX_ORN_CRYSTAL] = { 7, 8, mini_crystal_rows },
    [MBOX_ORN_PENGUIN] = { 7, 8, mini_penguin_rows },
    [MBOX_ORN_STOCKING] = { 7, 8, mini_stocking_rows },
    [MBOX_ORN_GINGERBREAD] = { 7, 8, mini_gingerbread_rows },
    [MBOX_ORN_CANDY_CANE] = { 5, 8, mini_candy_cane_rows },
    [MBOX_ORN_MITTENS] = { 9, 8, mini_mittens_rows },
    [MBOX_ORN_SLEIGH] = { 9, 8, mini_sleigh_rows },
    [MBOX_ORN_SANTA] = { 7, 8, mini_santa_rows },
    [MBOX_ORN_COCOA] = { 7, 8, mini_cocoa_rows },
};
static const sprite_t mini_gift_green = { 7, 8, mini_gift_green_rows };

// 每首曲目对应的两件罩内礼物。参考礼物(圣诞袜/姜饼人/拐杖糖/手套/雪橇/
// 圣诞老人/热可可 + 树/雪人/花环等)在 6 首歌里轮换出现。
static const uint8_t SONG_ORNAMENTS[MBOX_SONG_COUNT][2] = {
    [0] = { MBOX_ORN_SNOWMAN, MBOX_ORN_TREE },          // Silent Night
    [1] = { MBOX_ORN_WREATH, MBOX_ORN_MITTENS },        // Deck the Halls
    [2] = { MBOX_ORN_CANDY_CANE, MBOX_ORN_REINDEER },   // O Christmas Tree
    [3] = { MBOX_ORN_SANTA, MBOX_ORN_STOCKING },        // We Wish You a Merry Christmas
    [4] = { MBOX_ORN_COCOA, MBOX_ORN_PENGUIN },         // Twinkle Twinkle
    [5] = { MBOX_ORN_GINGERBREAD, MBOX_ORN_SLEIGH },    // Ode to Joy
};

void mbox_scene_ornaments_for_song(uint8_t song_index, uint8_t *a, uint8_t *b)
{
    const uint8_t idx = song_index < MBOX_SONG_COUNT ? song_index : 0;
    if (a) *a = SONG_ORNAMENTS[idx][0];
    if (b) *b = SONG_ORNAMENTS[idx][1];
}

void mbox_scene_gift_pos(uint8_t index, uint32_t anim_ms, int *x, int *y, int *depth)
{
    // 4 件礼物均分 90°,随 idle_ms 绕树公转(一轮约 4.6 s);
    // 暂停时 idle_ms 冻结,位置随之定格。
    const int phase = (int)((anim_ms / 72u) & 63u);
    const int a = (phase + (int)(index & 3u) * 16) & 63;
    const int cosv = SIN64[(a + 16) & 63];
    const int sinv = SIN64[a];
    if (x) *x = MBOX_TREE_CX + ((cosv * MBOX_ORBIT_RX) >> 14);
    if (y) *y = MBOX_ORBIT_CY + ((sinv * MBOX_ORBIT_RY) >> 14);
    if (depth) *depth = sinv; // <0 在树后, >=0 在树前
}

uint8_t mbox_scene_gift_kind(uint8_t song_index, uint8_t index)
{
    // 每首歌的 2 件季节礼物 + 2 只标准礼盒;树本身只固定在中央,不再参与公转。
    uint8_t oa = MBOX_ORN_GIFT, ob = MBOX_ORN_GIFT;
    mbox_scene_ornaments_for_song(song_index, &oa, &ob);
    if (oa == MBOX_ORN_TREE) oa = MBOX_ORN_GIFT;
    if (ob == MBOX_ORN_TREE) ob = MBOX_ORN_GIFT;
    switch (index & 3u) {
    case 0: return MBOX_ORN_GIFT;
    case 1: return oa;
    case 2: return MBOX_ORN_GIFT;
    default: return ob;
    }
}

static int hex_index(char c)
{
    if (c >= '1' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

static void draw_sprite(cv_t *cv, const sprite_t *sp, int left, int top, const uint16_t *pal)
{
    for (int r = 0; r < sp->h; ++r) {
        const char *row = sp->rows[r];
        for (int c = 0; c < sp->w; ++c) {
            const int idx = hex_index(row[c]);
            if (idx > 0 && idx < 16) px(cv, left + c, top + r, pal[idx]);
        }
    }
}

// ---------------------------------------------------------------------------
// 背景:夜空渐变、星星、极光、余烬
// ---------------------------------------------------------------------------

static void fill_sky_row(uint16_t *row, uint16_t a, uint16_t b, int cov, int y)
{
    // 120 px 是 4 的倍数:按 4 px 一组展开写,避免逐像素分支。
    if (cov <= 0) {
        for (int x = 0; x < MBOX_SCENE_W; x += 4) {
            row[x] = a; row[x + 1] = a; row[x + 2] = a; row[x + 3] = a;
        }
    } else if (cov >= 16) {
        for (int x = 0; x < MBOX_SCENE_W; x += 4) {
            row[x] = b; row[x + 1] = b; row[x + 2] = b; row[x + 3] = b;
        }
    } else {
        const uint8_t *bayer = BAYER4[y & 3];
        const uint16_t p0 = bayer[0] < cov ? b : a;
        const uint16_t p1 = bayer[1] < cov ? b : a;
        const uint16_t p2 = bayer[2] < cov ? b : a;
        const uint16_t p3 = bayer[3] < cov ? b : a;
        for (int x = 0; x < MBOX_SCENE_W; x += 4) {
            row[x] = p0; row[x + 1] = p1; row[x + 2] = p2; row[x + 3] = p3;
        }
    }
}

static void draw_sky(uint16_t *fb, const mbox_theme_t *th)
{
    for (int y = 0; y < MBOX_SCENE_H; ++y) {
        int cov; // 0..16
        uint16_t a, b;
        if (y < 14) {
            cov = 0;
            a = th->pal[1];
            b = th->pal[2];
        } else if (y < 48) {
            cov = (y - 14) * 16 / 34;
            a = th->pal[1];
            b = th->pal[2];
        } else if (y < 96) {
            cov = 16;
            a = th->pal[1];
            b = th->pal[2];
        } else if (y < 130) {
            cov = (y - 96) * 16 / 34;
            a = th->pal[2];
            b = th->pal[3];
        } else {
            cov = 16;
            a = th->pal[2];
            b = th->pal[3];
        }
        fill_sky_row(fb + y * MBOX_SCENE_W, a, b, cov, y);
    }
}

static void draw_aurora(uint16_t *fb, const mbox_theme_t *th, uint32_t ms)
{
    // 标题安全带:y < 40 只留给标题/星空,极光带从 y=40 开始。
    const int t = (int)((ms / 90) & 63);
    for (int x = 0; x < MBOX_SCENE_W; ++x) {
        const int i0 = (x * 3 + t) & 63;
        const int y0 = 42 + ((SIN64[i0] * 3) >> 14);
        const int i1 = (x * 2 - t * 2) & 63;
        const int y1 = 45 + ((SIN64[i1] * 2) >> 14);
        for (int y = y0; y < y0 + 2; ++y) {
            if (y >= 40 && y <= 47 && ((x + y) & 1) == 0) {
                px_raw(fb, x, y, th->pal[12]);
            }
        }
        for (int y = y1; y < y1 + 2; ++y) {
            if (y >= 40 && y <= 47 && ((x + y) & 1) == 1) {
                px_raw(fb, x, y, th->pal[11]);
            }
        }
        if (((x * 5) & 7) == 0 && y0 - 1 >= 40) px_raw(fb, x, y0 - 1, th->pal[4]);
    }
}

static void draw_stars(uint16_t *fb, const mbox_theme_t *th, uint32_t ms)
{
    static const struct {
        uint8_t x, y, phase, big;
    } STARS[] = {
        { 10, 40, 0, 0 },  { 24, 40, 2, 1 },  { 45, 41, 1, 0 },  { 70, 40, 3, 0 },
        { 88, 42, 0, 0 },  { 106, 40, 1, 1 }, { 8, 54, 2, 0 },   { 21, 62, 0, 0 },
        { 12, 74, 1, 1 },  { 20, 88, 3, 0 },  { 9, 98, 0, 0 },   { 111, 54, 2, 0 },
        { 98, 70, 1, 0 },  { 110, 82, 3, 1 }, { 100, 96, 0, 0 }, { 114, 43, 2, 0 },
    };
    const int n = (int)(sizeof(STARS) / sizeof(STARS[0]));
    const int tick = (int)((ms / 350) & 7);
    for (int i = 0; i < n; ++i) {
        if (th->sky_fx == 2 && (i & 1)) continue; // 炉火主题少一些星
        const int x = STARS[i].x;
        const int y = STARS[i].y;
        if (y < 40) continue; // 标题安全带
        const int twinkle = (tick + STARS[i].phase * 2) & 3;
        const uint16_t c = (twinkle == 0) ? th->pal[5] : th->pal[4];
        px_raw(fb, x, y, c);
        if (STARS[i].big) {
            px_raw(fb, x - 1, y, th->pal[5]);
            px_raw(fb, x + 1, y, th->pal[5]);
            px_raw(fb, x, y - 1, th->pal[5]);
            px_raw(fb, x, y + 1, th->pal[5]);
        }
    }
}

static void draw_ambient_snow(uint16_t *fb, const mbox_theme_t *th, uint32_t ms)
{
    // 罩外远景雪:与罩内"可被倾斜/摇动影响"的雪层形成前后两层。
    for (int i = 0; i < 14; ++i) {
        const uint32_t speed = 18u + (uint32_t)(i % 5) * 6u; // px/s
        const int y = 40 + (int)((((ms / 1000u) * speed) + (uint32_t)i * 23u) % 92u);
        const int drift = (int)((ms / (700u + (uint32_t)i * 90u)) % 17u) - 8;
        int x = (i * 41 + drift) % MBOX_SCENE_W;
        if (x < 0) x += MBOX_SCENE_W;
        const uint16_t c = (i % 3 == 0) ? th->pal[4] : th->pal[5];
        px_raw(fb, x, y, c);
        if (i % 5 == 0) px_raw(fb, x + 1, y, th->pal[5]);
    }
}

static void draw_embers(uint16_t *fb, const mbox_theme_t *th, uint32_t ms)
{
    for (int i = 0; i < 6; ++i) {
        const int rise = (int)((ms / 22 + (uint32_t)i * 37u) % 92u);
        const int y = 126 - rise;
        const int sx = (SIN64[(int)((ms / 45 + (uint32_t)i * 13u) & 63u)] * 4) >> 14;
        int x;
        if (i & 1) {
            x = 10 + (i * 3) % 16 + sx;
        } else {
            x = 100 + (i * 3) % 14 + sx;
        }
        if (y >= 36 && y <= 126) {
            const uint16_t c = (i & 1) ? th->pal[10] : th->pal[11];
            px_raw(fb, x, y, c);
            if ((i & 3) == 0 && y > 40) px_raw(fb, x, y + 1, th->pal[11]);
        }
    }
}

// ---------------------------------------------------------------------------
// 玻璃罩与内部挂饰 / 雪花
// ---------------------------------------------------------------------------

static void draw_dome_glow(cv_t *cv, const mbox_theme_t *th, bool playing, uint32_t flash_ms,
                           uint32_t anim_ms)
{
    int base_cov = playing ? 5 : 2;
    if (flash_ms > 0) base_cov += 5;
    const int pulse = (SIN64[(anim_ms / 90) & 63] * 2) >> 14; // -2..2
    int cov = base_cov + pulse;
    if (cov < 0) cov = 0;
    if (cov > 14) cov = 14;
    const int r_out = MBOX_DOME_R + MBOX_DOME_GLOW;
    const int r_in = MBOX_DOME_R + 1;
    for (int y = MBOX_DOME_CY - r_out; y <= MBOX_DOME_CY + r_out; ++y) {
        for (int x = MBOX_DOME_CX - r_out; x <= MBOX_DOME_CX + r_out; ++x) {
            const int dx = x - MBOX_DOME_CX;
            const int dy = y - MBOX_DOME_CY;
            const int d2 = dx * dx + dy * dy;
            if (d2 >= r_in * r_in && d2 <= r_out * r_out) {
                const int fade = (r_out * r_out - d2) * (cov + 2) / (r_out * r_out - r_in * r_in);
                px_dither(cv, x, y, th->pal[10], fade > 0 ? fade : cov / 2);
            }
        }
    }
}

static void draw_snow_mound(cv_t *cv, const mbox_theme_t *th)
{
    // 罩内底部雪堆:椭圆,中心 (60,106),rx=27,ry=10 → 顶部到 y≈96,
    // 给礼物留出完整轮廓,同时让雪下缘略遮住脚底。
    for (int y = 95; y <= 105; ++y) {
        for (int x = MBOX_DOME_CX - 28; x <= MBOX_DOME_CX + 28; ++x) {
            const int dx = x - MBOX_DOME_CX;
            const int dy = y - 106;
            if (dx * dx * 100 + dy * dy * 729 <= 729 * 100) {
                if (y <= 97 && ((x + y) & 1)) continue; // 顶部棋盘格柔边
                px(cv, x, y, th->pal[4]);
            }
        }
    }
    for (int i = 0; i < 10; ++i) {
        const int x = 42 + i * 4;
        const int y = 99 + ((i * 5) % 2);
        px(cv, x, y, th->pal[5]);
    }
}

static void draw_sprite_rim(cv_t *cv, const sprite_t *sp, int left, int top, const uint16_t *pal,
                            int first_row)
{
    // 暖金轮廓光:每行最左不透明像素的左侧补 1 px 高亮金。
    // first_row 之前的行不描边(树顶五角星要保持左右对称)。
    for (int r = first_row; r < sp->h; ++r) {
        const char *row = sp->rows[r];
        for (int c = 0; c < sp->w; ++c) {
            if (hex_index(row[c]) > 0) {
                if (c > 0) px(cv, left + c - 1, top + r, pal[10]);
                break;
            }
        }
    }
}

typedef struct {
    const sprite_t *sp;
    int x, y, depth;
} gift_draw_t;

static void draw_tree_and_gifts(cv_t *cv, const mbox_theme_t *th, const mbox_scene_t *s,
                                uint8_t song_index)
{
    gift_draw_t item[MBOX_GIFT_COUNT];

    for (int k = 0; k < MBOX_GIFT_COUNT; ++k) {
        const uint8_t kind = mbox_scene_gift_kind(song_index, (uint8_t)k);
        mbox_scene_gift_pos((uint8_t)k, s->idle_ms, &item[k].x, &item[k].y, &item[k].depth);
        item[k].sp = &mini_sprites[kind % MBOX_ORN_COUNT];
        if (kind == MBOX_ORN_GIFT && k == 2) item[k].sp = &mini_gift_green; // 两只礼盒换色
    }
    // 按深度从远到近排序(选择排序,4 项开销可忽略)。
    for (int i = 0; i < MBOX_GIFT_COUNT; ++i) {
        int best = i;
        for (int j = i + 1; j < MBOX_GIFT_COUNT; ++j) {
            if (item[j].depth < item[best].depth) best = j;
        }
        if (best != i) {
            const gift_draw_t tmp = item[i];
            item[i] = item[best];
            item[best] = tmp;
        }
    }

    // 圣诞树永远固定在球体正中央,不随公转/主题移动。
    const sprite_t *tree = &sprites[MBOX_ORN_TREE];
    const int tree_left = MBOX_TREE_CX - tree->w / 2;
    const int tree_top = MBOX_TREE_BASE_Y - tree->h + 1;

    for (int pass = 0; pass < 2; ++pass) {
        for (int k = 0; k < MBOX_GIFT_COUNT; ++k) {
            const bool behind = item[k].depth < 0;
            if ((pass == 0) != behind) continue;
            const sprite_t *sp = item[k].sp;
            const int left = item[k].x - sp->w / 2;
            const int top = item[k].y - sp->h + 1;
            draw_sprite(cv, sp, left, top, th->pal);
            draw_sprite_rim(cv, sp, left, top, th->pal, 0);
        }
        if (pass == 0) {
            // 树画在远侧礼物之后、近侧礼物之前;前 9 行是五角星,不描边以保持对称。
            draw_sprite(cv, tree, tree_left, tree_top, th->pal);
            draw_sprite_rim(cv, tree, tree_left, tree_top, th->pal, 9);
        }
    }
}

static void draw_dome_snow(cv_t *cv, const mbox_theme_t *th, const mbox_scene_t *s)
{
    for (int i = 0; i < MBOX_SNOW_FLAKES; ++i) {
        const mbox_flake_t *f = &s->snow.flakes[i];
        const int inner_r = MBOX_DOME_R - 3;
        const int sx = MBOX_DOME_CX +
                       ((mbox_snow_px(f->x_q8) - MBOX_SNOW_CENTER) * inner_r) / MBOX_SNOW_RADIUS;
        const int sy = MBOX_DOME_CY +
                       ((mbox_snow_px(f->y_q8) - MBOX_SNOW_CENTER) * inner_r) / MBOX_SNOW_RADIUS;
        if (f->size <= 2) {
            px(cv, sx, sy, th->pal[5]); // 远层:冷银小点
        } else if (f->size == 3) {
            px(cv, sx, sy, th->pal[4]);
        } else {
            // 近层:2x2 雪花,带一点冷灰副像素
            px(cv, sx, sy, th->pal[4]);
            px(cv, sx + 1, sy, th->pal[4]);
            px(cv, sx, sy + 1, th->pal[4]);
            px(cv, sx + 1, sy + 1, th->pal[5]);
        }
    }
}

static void draw_turntable(cv_t *cv, const mbox_theme_t *th, const mbox_scene_t *s);

static void draw_dome(cv_t *cv, const mbox_theme_t *th, const mbox_scene_t *s, uint8_t song_index)
{
    // 玻璃罩底色:由上到下从深空渐变到略亮,带一点斜向高光。
    for (int y = MBOX_DOME_CY - MBOX_DOME_R; y <= MBOX_DOME_CY + MBOX_DOME_R; ++y) {
        for (int x = MBOX_DOME_CX - MBOX_DOME_R; x <= MBOX_DOME_CX + MBOX_DOME_R; ++x) {
            const int dx = x - MBOX_DOME_CX;
            const int dy = y - MBOX_DOME_CY;
            if (dx * dx + dy * dy > MBOX_DOME_R * MBOX_DOME_R) continue;
            const int lvl = (y - (MBOX_DOME_CY - MBOX_DOME_R)) * 16 / (2 * MBOX_DOME_R);
            const int b = BAYER4[y & 3][x & 3];
            const uint16_t c = (b < lvl) ? th->pal[3] : th->pal[1];
            px_raw(cv->fb, x, y, c);
        }
    }
    // 罩内中央衬底:柔和椭圆暗部,让暖金轮廓光下的礼物更立体。
    for (int y = 54; y <= 104; ++y) {
        for (int x = 33; x <= 87; ++x) {
            const int dx = x - MBOX_DOME_CX;
            const int dy = y - 80;
            if (dx * dx + (y - MBOX_DOME_CY) * (y - MBOX_DOME_CY) > 28 * 28) continue;
            if (dx * dx * 100 + dy * dy * 144 > 100 * 26 * 26) continue;
            if (BAYER4[y & 3][x & 3] < 5) px_raw(cv->fb, x, y, th->pal[1]);
        }
    }
    // 罩内高光弧(左上),加入一点暖金反光。
    static const uint8_t HL[][2] = {
        { 35, 66 }, { 37, 62 }, { 38, 59 }, { 40, 55 }, { 44, 52 }, { 47, 50 },
    };
    for (int i = 0; i < (int)(sizeof(HL) / sizeof(HL[0])); ++i) {
        px_raw(cv->fb, HL[i][0], HL[i][1], th->pal[4]);
        px_raw(cv->fb, HL[i][0] + 1, HL[i][1], (i < 3) ? th->pal[10] : th->pal[5]);
    }
    px_raw(cv->fb, 49, 47, th->pal[4]);

    // 罩内内容用圆形裁剪,半径 R-3(避免压到玻璃轮廓)。
    const bool old_clip = cv->clip;
    const int old_cx = cv->clip_cx, old_cy = cv->clip_cy, old_r2 = cv->clip_r2;
    cv->clip = true;
    cv->clip_cx = MBOX_DOME_CX;
    cv->clip_cy = MBOX_DOME_CY;
    cv->clip_r2 = (MBOX_DOME_R - 3) * (MBOX_DOME_R - 3);

    draw_snow_mound(cv, th);
    draw_turntable(cv, th, s);
    draw_tree_and_gifts(cv, th, s, song_index);
    draw_dome_snow(cv, th, s);

    cv->clip = old_clip;
    cv->clip_cx = old_cx;
    cv->clip_cy = old_cy;
    cv->clip_r2 = old_r2;

    // 玻璃轮廓 2px:外圈冷银,左上暖白高光;底部接金色口沿。
    for (int y = MBOX_DOME_CY - MBOX_DOME_R; y <= MBOX_DOME_CY + MBOX_DOME_R; ++y) {
        for (int x = MBOX_DOME_CX - MBOX_DOME_R; x <= MBOX_DOME_CX + MBOX_DOME_R; ++x) {
            const int dx = x - MBOX_DOME_CX;
            const int dy = y - MBOX_DOME_CY;
            const int d2 = dx * dx + dy * dy;
            const int r = MBOX_DOME_R;
            if (d2 <= r * r && d2 > (r - 1) * (r - 1)) {
                const bool warm = (dx < 0 && dy < 0);
                px_raw(cv->fb, x, y, warm ? th->pal[4] : th->pal[5]);
            } else if (d2 <= (r - 1) * (r - 1) && d2 > (r - 2) * (r - 2)) {
                const bool lit = (dx < 0 && dy < 0 && dx > -r);
                px_raw(cv->fb, x, y, lit ? th->pal[10] : th->pal[2]);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// 机芯:玻璃罩内的转台与底座上的滚筒/齿轮机械窗
// ---------------------------------------------------------------------------

static void draw_line(cv_t *cv, int x0, int y0, int x1, int y1, uint16_t color)
{
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (int guard = 0; guard < 40; ++guard) {
        px(cv, x0, y0, color);
        if (x0 == x1 && y0 == y1) break;
        const int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void draw_gear(cv_t *cv, int cx, int cy, int r, uint32_t phase, const mbox_theme_t *th)
{
    if (r < 2) return;
    fill_circle(cv, cx, cy, r, th->pal[9]);
    fill_circle(cv, cx, cy, r - 1, th->pal[8]);
    for (int k = 0; k < 8; ++k) {
        const int a = ((int)phase + k * 8) & 63;
        const int tx = cx + ((SIN64[(a + 16) & 63] * r) >> 14);
        const int ty = cy + ((SIN64[a] * r) >> 14);
        px(cv, tx, ty, th->pal[10]); // 齿尖金色
    }
    if (r >= 3) {
        for (int k = 0; k < 3; ++k) {
            const int a = ((int)phase + k * 21) & 63;
            const int ex = cx + ((SIN64[(a + 16) & 63] * (r - 1)) >> 14);
            const int ey = cy + ((SIN64[a] * (r - 1)) >> 14);
            draw_line(cv, cx, cy, ex, ey, th->pal[6]);
        }
    }
    px(cv, cx, cy, th->pal[10]);
}

static void draw_mechanism(cv_t *cv, const mbox_theme_t *th, const mbox_scene_t *s, bool playing)
{
    // 统一机芯窗:x=30..79, y=105..114(10 行)。黄铜框内:冷银滚筒 + 冷银音梳
    // + 右侧黄铜齿轮对,黑色腔体让金属件更突出。
    const int wx = 30, wy = 105, ww = 50, wh = 10;
    fill_rect(cv, wx, wy, ww, wh, th->pal[9]);
    fill_rect(cv, wx, wy, ww, 1, th->pal[10]);
    fill_rect(cv, wx + 1, wy + 1, ww - 2, wh - 2, th->pal[0]);
    for (int x = wx + 1; x < wx + ww - 1; x += 2) px(cv, x, wy + 1, th->pal[6]); // 腔体顶部过渡
    // 窗框螺钉
    px(cv, wx + 1, wy + 1, th->pal[10]);
    px(cv, wx + ww - 2, wy + 1, th->pal[10]);
    px(cv, wx + 1, wy + wh - 2, th->pal[6]);
    px(cv, wx + ww - 2, wy + wh - 2, th->pal[6]);

    const uint32_t spin = playing ? s->anim_ms : 0u;
    // 滚筒:冷银筒身 + 黄铜端盖,拨针随播放向左滚动。
    const int cx0 = wx + 3, cy0 = wy + 2, cw = 20, ch = 4;
    fill_rect(cv, cx0, cy0, cw, ch, th->pal[5]);
    fill_rect(cv, cx0, cy0, cw, 1, th->pal[4]);
    fill_rect(cv, cx0, cy0 + ch - 1, cw, 1, th->pal[6]);
    fill_rect(cv, cx0, cy0, 1, ch, th->pal[9]);
    fill_rect(cv, cx0 + cw - 1, cy0, 1, ch, th->pal[9]);
    const int period = cw - 4;
    const int shift = playing ? (int)((spin / 42u) % (uint32_t)period) : 0;
    for (int k = 0; k < 12; ++k) {
        int off = (k * 7 + (k & 3)) % period - shift;
        if (off < 0) off += period;
        const int py = cy0 + 1 + (k % 2);
        const uint16_t pc = (k & 1) ? th->pal[4] : th->pal[10];
        px(cv, cx0 + 2 + off, py, pc);
    }
    // 音梳:冷银梳条 + 细齿,播放时轻颤。
    const int comb_y = wy + 6; // y=111
    fill_rect(cv, cx0, comb_y, cw, 1, th->pal[5]);
    const int vib = playing ? (int)((spin / 110u) & 1u) : 0;
    for (int k = 0; k < 10; ++k) {
        const int tx = cx0 + 1 + k * 2;
        px(cv, tx, comb_y + 1 - vib, th->pal[4]);
        px(cv, tx, comb_y + 2 - vib, th->pal[5]);
    }
    // 右侧黄铜齿轮对
    draw_gear(cv, wx + 33, wy + 4, 3, spin / 38u, th);
    draw_gear(cv, wx + 40, wy + 6, 2, (uint32_t)(0u - spin / 38u), th);
    // 机芯夹板螺钉
    px(cv, wx + ww - 3, wy + 3, th->pal[10]);
    px(cv, wx + ww - 4, wy + 3, th->pal[9]);
    // 玻璃反光:左上斜线 + 右下角短线
    px(cv, wx + 2, wy + 2, th->pal[4]);
    px(cv, wx + 3, wy + 2, th->pal[5]);
    px(cv, wx + 4, wy + 2, th->pal[5]);
    px(cv, wx + ww - 3, wy + wh - 3, th->pal[5]);
    px(cv, wx + ww - 4, wy + wh - 3, th->pal[5]);
}

static void draw_turntable(cv_t *cv, const mbox_theme_t *th, const mbox_scene_t *s)
{
    // 玻璃罩底部的旋转托盘:椭圆轨道 + 4 颗随音乐旋转的亮珠。
    const int cx = MBOX_DOME_CX, cy = 97;
    for (int a = 0; a < 64; a += 2) {
        const int x = cx + ((SIN64[(a + 16) & 63] * 20) >> 14);
        const int y = cy + ((SIN64[a] * 4) >> 14);
        px(cv, x, y, (a & 3) ? th->pal[9] : th->pal[6]);
    }
    const int phase = (int)((s->anim_ms / 72u) & 63u);
    for (int k = 0; k < 4; ++k) {
        const int a = (phase + k * 16) & 63;
        const int x = cx + ((SIN64[(a + 16) & 63] * 20) >> 14);
        const int y = cy + ((SIN64[a] * 4) >> 14);
        px(cv, x, y, th->pal[4]);
        if (k == 0) {
            // 亮珠身后拖一格金色尾迹,转动方向一眼可见。
            const int ta = (a - 2) & 63;
            const int tx = cx + ((SIN64[(ta + 16) & 63] * 18) >> 14);
            const int ty = cy + ((SIN64[ta] * 4) >> 14);
            px(cv, tx, ty, th->pal[10]);
        }
    }
}

// ---------------------------------------------------------------------------
// 地面雪坡、底座、发条钥匙
// ---------------------------------------------------------------------------

static void draw_ground(cv_t *cv, const mbox_theme_t *th)
{
    for (int x = 0; x < MBOX_SCENE_W; ++x) {
        const int wave = (SIN64[(x * 4) & 63] * 2) >> 14; // -2..2
        const int top = 122 + wave;
        for (int y = top; y <= 134; ++y) {
            uint16_t c = th->pal[3];
            if (y == top) {
                c = th->pal[5];
            } else if (y == top + 1 && ((x + y) & 1)) {
                c = th->pal[5];
            }
            px(cv, x, y, c);
        }
        if ((x % 11) == 3) px(cv, x, top + 3, th->pal[4]);
        if ((x % 17) == 9) px(cv, x, top + 4, th->pal[4]);
    }
}

static void draw_brass_foot(cv_t *cv, const mbox_theme_t *th, int x, int y, int w)
{
    // 卷脚黄铜小脚:上窄下宽,左侧高光、底部深阴影。
    fill_rect(cv, x + 1, y, w - 2, 1, th->pal[9]);
    fill_rect(cv, x, y + 1, w, 2, th->pal[9]);
    fill_rect(cv, x + 1, y + 3, w - 2, 1, th->pal[6]);
    px(cv, x + 1, y + 1, th->pal[10]);
    px(cv, x + 2, y + 1, th->pal[10]);
    px(cv, x + w - 2, y + 1, th->pal[6]);
    px(cv, x + w - 1, y + 2, th->pal[6]);
}

static void draw_inlay(cv_t *cv, const mbox_theme_t *th, int x0, int x1, int y0, int y1)
{
    // 统一深漆盒身上的主题窄镶嵌(左右侧板):保留四套主题辨识度。
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            uint16_t c = th->pal[6];
            switch (th->base_style) {
            case MBOX_BASE_WOOD:
                if (((x - x0) % 3) == 0) c = th->pal[7];
                if (((y - y0) % 4) == 1 && ((x - x0) % 3) == 1) c = th->pal[8];
                break;
            case MBOX_BASE_CANDY:
                c = (((x + y) / 2) & 1) ? th->pal[11] : th->pal[14];
                break;
            case MBOX_BASE_HEARTH:
                c = (y == y0 || ((x - x0) % 5) == 0) ? th->pal[6] : th->pal[7];
                if ((x == x0 + (x1 - x0) / 2) && (y == y0 + (y1 - y0) / 2)) c = th->pal[10];
                break;
            case MBOX_BASE_ICE:
                c = (((x - x0) + (y - y0)) % 5 == 0) ? th->pal[5] : th->pal[7];
                if (((x - x0) - (y - y0)) % 7 == 0) c = th->pal[8];
                break;
            }
            px(cv, x, y, c);
        }
    }
    // 黄金细边框
    for (int x = x0; x <= x1; ++x) {
        px(cv, x, y0 - 1, th->pal[9]);
        px(cv, x, y1 + 1, th->pal[9]);
    }
    for (int y = y0; y <= y1; ++y) {
        px(cv, x0 - 1, y, th->pal[9]);
        px(cv, x1 + 1, y, th->pal[9]);
    }
}

static void draw_key(cv_t *cv, const mbox_theme_t *th, const mbox_scene_t *s)
{
    cv_t tmp = *cv;
    tmp.clip = false;
    // 轴座(黄铜圆座)贴住箱体右侧
    fill_circle(&tmp, MBOX_KEY_BOSS_X, MBOX_KEY_CY, 3, th->pal[9]);
    fill_circle(&tmp, MBOX_KEY_BOSS_X, MBOX_KEY_CY, 2, th->pal[8]);
    px(&tmp, MBOX_KEY_BOSS_X - 1, MBOX_KEY_CY - 2, th->pal[10]);
    px(&tmp, MBOX_KEY_BOSS_X + 1, MBOX_KEY_CY + 1, th->pal[6]);
    px(&tmp, MBOX_KEY_BOSS_X, MBOX_KEY_CY, th->pal[6]); // 轴孔
    // 短轴
    fill_rect(&tmp, MBOX_KEY_BOSS_X + 2, MBOX_KEY_CY - 1, 6, 2, th->pal[9]);
    fill_rect(&tmp, MBOX_KEY_BOSS_X + 2, MBOX_KEY_CY - 1, 5, 1, th->pal[10]);
    px(&tmp, MBOX_KEY_BOSS_X + 7, MBOX_KEY_CY, th->pal[6]);

    // 双孔蝶形把手:正对镜头时两孔上下排布;绕水平轴侧转时沿水平方向压缩,
    // 接近 90° 时只剩 1 px 厚的竖边,两个孔位始终透出背后画面。
    int cos_q;
    if (s->flash_ms > 0) {
        // 只有上发条反馈期间(600 ms)才转动:本地时间 0..600 ms 正好走完
        // 64 步一圈,150/450 ms 附近压成 1 px 竖边,之后回到正向。
        const uint32_t key_ms = 600u - (s->flash_ms > 600u ? 600u : s->flash_ms);
        const int ki = (int)(((key_ms * 64u) / 600u) & 63u);
        cos_q = SIN64[(ki + 16) & 63];
    } else {
        cos_q = 16384; // 未上发条 / 播放中 / 暂停时停在正向,双孔清晰可辨
    }
    int rx = (abs(cos_q) * 3 + 8192) >> 14;
    if (rx < 1) rx = 1;
    if (rx > 3) rx = 3;
    const int cx = MBOX_KEY_CX;
    for (int loop = 0; loop < 2; ++loop) {
        const int cy = MBOX_KEY_CY + (loop ? 4 : -4);
        if (rx == 1) {
            for (int dy = -3; dy <= 3; ++dy) {
                px(&tmp, cx, cy + dy, th->pal[9]);
                px(&tmp, cx + 1, cy + dy, th->pal[6]);
                if (dy >= -2 && dy <= 2) px(&tmp, cx - 1, cy + dy, th->pal[10]);
            }
        } else {
            for (int a = 0; a < 64; a += 2) {
                const int ex = cx + ((SIN64[(a + 16) & 63] * rx) >> 14);
                const int ey = cy + ((SIN64[a] * 3) >> 14);
                uint16_t c = th->pal[9];
                if (cos_q >= 0 && ex == cx - rx) c = th->pal[10];
                else if (cos_q < 0 && ex == cx + rx) c = th->pal[10];
                else if (ey == cy + 3) c = th->pal[6];
                px(&tmp, ex, ey, c);
            }
        }
    }
    // 两孔之间的收腰
    px(&tmp, cx, MBOX_KEY_CY, th->pal[9]);
    if (rx >= 2) {
        px(&tmp, cx - 1, MBOX_KEY_CY, th->pal[10]);
        px(&tmp, cx + 1, MBOX_KEY_CY, th->pal[6]);
    }
}

static void draw_base(cv_t *cv, const mbox_theme_t *th, const mbox_scene_t *s, bool playing)
{
    const int bx = MBOX_BASE_X;
    const int bw = MBOX_BASE_W;

    // 雪地接触阴影(横向椭圆投影)
    for (int y = 118; y <= 127; ++y) {
        for (int x = 16; x <= 103; ++x) {
            const int dx = x - 60;
            const int dy = y - 122;
            if (dx * dx * 16 + dy * dy * 360 <= 42 * 42 * 16) {
                px_dither(cv, x, y, th->pal[1], 8);
            }
        }
    }

    // 后排暗脚(透视)
    fill_rect(cv, 44, 117, 5, 2, th->pal[6]);
    fill_rect(cv, 71, 117, 5, 2, th->pal[6]);
    px(cv, 44, 117, th->pal[7]);
    px(cv, 71, 117, th->pal[7]);

    // 前排黄铜卷脚
    draw_brass_foot(cv, th, 28, 117, 10);
    draw_brass_foot(cv, th, 82, 117, 10);

    // 顶盖:奶油搪瓷 + 金色花环钉边(四套主题统一身份)
    fill_rect(cv, bx, 101, bw, 1, th->pal[9]);
    px(cv, bx + 1, 101, th->pal[10]);
    fill_rect(cv, bx, 102, bw, 2, th->pal[14]);
    for (int x = bx + 3; x < bx + bw - 2; x += 4) px(cv, x, 102, th->pal[9]);
    fill_rect(cv, bx, 104, bw, 1, th->pal[9]);
    px(cv, bx + 2, 104, th->pal[10]);
    px(cv, bx + bw - 3, 104, th->pal[10]);

    // 深漆箱体 + 主题镶嵌侧板
    fill_rect(cv, bx, 105, bw, 11, th->pal[6]);
    for (int x = bx + 2; x < bx + bw - 2; x += 2) px(cv, x, 105, th->pal[7]);
    draw_inlay(cv, th, 24, 29, 107, 113);
    draw_inlay(cv, th, 80, 95, 107, 113);
    fill_rect(cv, bx, 115, bw, 1, th->pal[9]); // 底部金边
    fill_rect(cv, bx, 116, bw, 1, th->pal[6]); // 底边阴影
    px(cv, bx + 2, 115, th->pal[10]);
    px(cv, bx + bw - 3, 115, th->pal[10]);
    // 四角铆钉
    px(cv, bx + 1, 106, th->pal[10]);
    px(cv, bx + bw - 2, 106, th->pal[10]);
    px(cv, bx + 1, 114, th->pal[9]);
    px(cv, bx + bw - 2, 114, th->pal[9]);

    // 正面机芯窗:滚筒、音梳与齿轮
    draw_mechanism(cv, th, s, playing);

    // 发条把手
    draw_key(cv, th, s);
}

static void draw_flash(cv_t *cv, const mbox_theme_t *th, uint32_t flash_ms)
{
    if (flash_ms == 0) return;
    const int elapsed = 600 - (int)(flash_ms > 600 ? 600 : flash_ms); // 0..600
    const int burst = elapsed / 30; // 扩散
    for (int k = 0; k < 8; ++k) {
        if (((elapsed / 55 + k) & 1) != 0) continue;
        const int a = (k * 8) & 63;
        const int rad = 6 + (burst > 8 ? 8 : burst);
        const int sx = MBOX_KEY_CX + ((SIN64[(a + 16) & 63] * rad) >> 14);
        const int sy = MBOX_KEY_CY + ((SIN64[a] * rad) >> 14);
        px(cv, sx, sy, th->pal[10]);
        if ((k & 1) == 0) {
            px(cv, sx - 1, sy, th->pal[4]);
            px(cv, sx + 1, sy, th->pal[4]);
        }
    }
    // 罩内雪晶上发条反馈:金/白/冷银微粒绕内景旋转上升
    cv_t tmp = *cv;
    tmp.clip = true;
    tmp.clip_cx = MBOX_DOME_CX;
    tmp.clip_cy = MBOX_DOME_CY;
    tmp.clip_r2 = (MBOX_DOME_R - 3) * (MBOX_DOME_R - 3);
    for (int k = 0; k < 12; ++k) {
        const int a = ((elapsed / 9) + k * 5) & 63;
        const int rad = 12 + (k % 3) * 5;
        const int sx = MBOX_DOME_CX + ((SIN64[(a + 16) & 63] * rad) >> 14);
        const int sy = 79 + ((SIN64[a] * ((rad * 2) / 3)) >> 14) - (elapsed * 5) / 100;
        const uint16_t c = (k % 3 == 0) ? th->pal[4]
                                       : ((k % 3 == 1) ? th->pal[10] : th->pal[5]);
        px(&tmp, sx, sy, c);
        if ((k & 3) == 0) {
            px(&tmp, sx - 1, sy, th->pal[4]);
            px(&tmp, sx + 1, sy, th->pal[4]);
        }
    }
    // 玻璃罩顶部的小星芒
    if (((elapsed / 60) & 1) == 0) {
        px(cv, 83, 46, th->pal[4]);
        px(cv, 82, 46, th->pal[10]);
        px(cv, 84, 46, th->pal[10]);
        px(cv, 83, 45, th->pal[10]);
        px(cv, 83, 47, th->pal[10]);
    }
}

static void draw_notes(cv_t *cv, const mbox_theme_t *th, const mbox_scene_t *s)
{
    static const sprite_t note_sp = { 4, 7, note_rows };
    const int cyc = (int)(s->anim_ms % 1700u);
    for (int side = 0; side < 2; ++side) {
        const int p = (side == 0) ? cyc : (cyc + 520) % 1700;
        if (p > 1450) continue;
        const int y = 100 - p / 20; // 100 -> 28 之前就结束
        const int drift = p / 120;
        int x;
        if (side == 0) {
            x = 15 + drift;
        } else {
            x = 101 - drift;
        }
        if (y < 42 || y > 100) continue;
        const uint16_t tint = (p < 1100) ? th->pal[10] : th->pal[5];
        for (int r = 0; r < note_sp.h; ++r) {
            for (int c = 0; c < note_sp.w; ++c) {
                const int idx = hex_index(note_sp.rows[r][c]);
                if (idx > 0) px(cv, x + c, y + r, (idx == 9) ? tint : th->pal[4]);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// HUD / 文字
// ---------------------------------------------------------------------------

static void format_uint(char *out, int value, int min_digits)
{
    char tmp[8];
    int n = 0;
    if (value < 0) value = 0;
    do {
        tmp[n++] = (char)('0' + value % 10);
        value /= 10;
    } while (value > 0);
    int o = 0;
    for (int i = n; i < min_digits; ++i) out[o++] = '0';
    while (n > 0) out[o++] = tmp[--n];
    out[o] = 0;
}

static void draw_hud(uint16_t *fb, const mbox_theme_t *th, const mbox_ui_model_t *m)
{
    // 左上:曲序 n/total
    char idx[12];
    format_uint(idx, (int)m->song_index + 1, 1);
    int l = (int)strlen(idx);
    idx[l++] = '/';
    format_uint(idx + l, (int)(m->song_count ? m->song_count : 1), 1);

    // 右上:电量百分比(右对齐) + 电池图标
    char pct[8];
    if (m->battery_soc < 0) {
        pct[0] = '-';
        pct[1] = '-';
        pct[2] = 0;
    } else {
        int soc = m->battery_soc > 100 ? 100 : m->battery_soc;
        format_uint(pct, soc, 1);
        l = (int)strlen(pct);
        pct[l++] = '%';
        pct[l] = 0;
    }
    const int pct_w = mbox_px_text_width(pct);
    text_draw_raw(fb, 95 - pct_w, MBOX_HUD_Y, pct, th->pal[4]);
    text_draw_raw(fb, 9, MBOX_HUD_Y, idx, th->pal[4]);

    // 电池:外框 12x7,x=97..108,y=6..12;电极 x=109..110。
    const int bx0 = 97, by0 = 6, bw = 12, bh = 7;
    for (int x = bx0; x < bx0 + bw; ++x) {
        px_raw(fb, x, by0, th->pal[5]);
        px_raw(fb, x, by0 + bh - 1, th->pal[5]);
    }
    for (int y = by0; y < by0 + bh; ++y) {
        px_raw(fb, bx0, y, th->pal[5]);
        px_raw(fb, bx0 + bw - 1, y, th->pal[5]);
    }
    fill_rect(&(cv_t){ .fb = fb }, bx0 + 1, by0 + 1, bw - 2, bh - 2, th->pal[1]);
    px_raw(fb, bx0 + bw, by0 + 2, th->pal[5]);
    px_raw(fb, bx0 + bw, by0 + 3, th->pal[5]);
    px_raw(fb, bx0 + bw, by0 + 4, th->pal[5]);
    if (m->battery_soc >= 0) {
        int soc = m->battery_soc > 100 ? 100 : m->battery_soc;
        int fillw = (soc * (bw - 2) + 50) / 100;
        if (fillw < 1 && soc > 0) fillw = 1;
        uint16_t c = th->pal[12];
        if (soc <= 20) c = th->pal[11];
        else if (soc <= 40) c = th->pal[9];
        if (fillw > bw - 2) fillw = bw - 2;
        if (fillw > 0) fill_rect(&(cv_t){ .fb = fb }, bx0 + 1, by0 + 1, fillw, bh - 2, c);
    }
}

static void draw_texts(uint16_t *fb, const mbox_theme_t *th, const mbox_scene_t *s,
                       const mbox_ui_model_t *m)
{
    // 标题 1~2 行
    char lines[2][MBOX_TITLE_LINE_MAX + 1];
    const int nl = mbox_px_wrap_title(m->song_title, lines);
    if (nl == 1) {
        text_draw_center(fb, MBOX_TITLE_Y_SINGLE, lines[0], th->pal[4], th->pal[1]);
    } else if (nl == 2) {
        text_draw_center(fb, MBOX_TITLE_Y1, lines[0], th->pal[4], th->pal[1]);
        text_draw_center(fb, MBOX_TITLE_Y2, lines[1], th->pal[4], th->pal[1]);
    }

    // 状态行
    char status[32];
    uint16_t scolor = th->pal[4];
    if (!m->audio_ok) {
        strcpy(status, "AUDIO ERROR");
        scolor = th->pal[11];
    } else if (m->show_wind) {
        strcpy(status, "WOUND +1");
        scolor = th->pal[10];
    } else if (m->show_theme) {
        strcpy(status, "THEME: ");
        strncat(status, mbox_themes[m->theme % MBOX_THEME_COUNT].name, 12);
        scolor = th->pal[10];
    } else if (m->show_volume) {
        char pct[8];
        format_uint(pct, m->volume > 100 ? 100 : (int)m->volume, 1);
        strcpy(status, "VOL ");
        strcat(status, pct);
        strcat(status, "%");
        scolor = th->pal[10];
    } else if (m->state == MBOX_ST_PLAYING) {
        strcpy(status, "NOW PLAYING");
        scolor = th->pal[4];
    } else if (m->state == MBOX_ST_PAUSED) {
        strcpy(status, "PAUSED");
        scolor = th->pal[4];
    } else {
        strcpy(status, m->motion_ready ? "SHAKE OR OK TO WIND" : "PRESS OK TO WIND");
        scolor = th->pal[4];
    }
    text_draw_center(fb, MBOX_STATUS_Y, status, scolor, th->pal[1]);

    // 提示行(两段轮换;暂停时冻结在第一段)
    static const char *const HINTS[3][2] = {
        { "UP/DN: SONG", "HOLD UP/DN: THEME" },
        { "HOLD UP/DN: VOL", "OK: WIND +1" },
        { "HOLD OK: RESUME", "HOLD UP/DN: THEME" },
    };
    int hint_state = 0;
    if (m->state == MBOX_ST_PLAYING) hint_state = 1;
    else if (m->state == MBOX_ST_PAUSED) hint_state = 2;
    const int hi = (m->state == MBOX_ST_PAUSED) ? 1 : (int)((s->idle_ms / 2500) & 1);
    text_draw_center(fb, MBOX_HINT_Y, HINTS[hint_state][hi], th->pal[5], th->pal[1]);
}

// ---------------------------------------------------------------------------
// 对外 API
// ---------------------------------------------------------------------------

void mbox_scene_init(mbox_scene_t *s, uint32_t seed)
{
    if (!s) return;
    memset(s, 0, sizeof(*s));
    mbox_snow_init(&s->snow, seed);
    s->rng = seed ? seed : 0x13579BDFu;
}

void mbox_scene_flash_wind(mbox_scene_t *s)
{
    if (!s) return;
    s->flash_ms = 600;
}

void mbox_scene_update(mbox_scene_t *s, const mbox_ui_model_t *m, uint32_t dt_ms)
{
    if (!s || !m) return;
    if (dt_ms > 100) dt_ms = 100;
    if (m->state != MBOX_ST_PAUSED) {
        s->idle_ms += dt_ms;
        if (m->state == MBOX_ST_PLAYING) s->anim_ms += dt_ms;
        // 平滑风力(摇一摇/倾斜输入)并驱动雪花。
        s->wind_sx = (int16_t)(s->wind_sx + ((int32_t)m->wind_x - s->wind_sx) / 4);
        s->wind_sy = (int16_t)(s->wind_sy + ((int32_t)m->wind_y - s->wind_sy) / 4);
        mbox_snow_update(&s->snow, dt_ms, s->wind_sx, s->wind_sy);
    }
    if (s->flash_ms > 0) {
        s->flash_ms = (dt_ms >= s->flash_ms) ? 0 : s->flash_ms - dt_ms;
    }
}

void mbox_scene_draw(const mbox_scene_t *s, const mbox_ui_model_t *m, uint16_t *fb)
{
    if (!s || !m || !fb) return;
    const mbox_theme_t *th = &mbox_themes[m->theme % MBOX_THEME_COUNT];
    const bool playing = (m->state == MBOX_ST_PLAYING);

    draw_sky(fb, th);
    if (th->sky_fx == 1) draw_aurora(fb, th, s->idle_ms);
    draw_stars(fb, th, s->idle_ms);
    if (th->sky_fx == 2) draw_embers(fb, th, s->idle_ms);
    draw_ambient_snow(fb, th, s->idle_ms);

    cv_t cv = { .fb = fb, .clip = false };

    draw_dome_glow(&cv, th, playing, s->flash_ms, s->anim_ms);
    draw_dome(&cv, th, s, m->song_index);
    draw_ground(&cv, th);
    draw_base(&cv, th, s, playing);
    draw_flash(&cv, th, s->flash_ms);
    if (playing) draw_notes(&cv, th, s);

    draw_hud(fb, th, m);
    draw_texts(fb, th, s, m);
}
