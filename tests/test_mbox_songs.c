// tests/test_mbox_songs.c —— 曲库表合法性(主机测试)。
#include <stdio.h>
#include <string.h>

#include "mbox_scene.h"
#include "mbox_songs.h"

#define CHECK(cond)                                                                  \
    do {                                                                             \
        if (!(cond)) {                                                               \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            return 1;                                                                \
        }                                                                            \
    } while (0)

int main(void)
{
    CHECK(MBOX_SONG_COUNT == 6);
    CHECK(MBOX_TICKS_PER_BEAT == 16);

    // 曲目顺序:圣诞 4 首 + 公版经典 2 首。Fur Elise、Jingle Bells、
    // Canon in D 已移除,不再出现在曲库中。
    CHECK(strcmp(mbox_songs[0].name, "Silent Night") == 0);
    CHECK(strcmp(mbox_songs[1].name, "Deck the Halls") == 0);
    CHECK(strcmp(mbox_songs[2].name, "O Christmas Tree") == 0);
    CHECK(strcmp(mbox_songs[3].name, "We Wish You a Merry Christmas") == 0);
    CHECK(strcmp(mbox_songs[4].name, "Twinkle Twinkle") == 0);
    CHECK(strcmp(mbox_songs[5].name, "Ode to Joy") == 0);
    for (int i = 0; i < MBOX_SONG_COUNT; ++i) {
        CHECK(strcmp(mbox_songs[i].name, "Fur Elise") != 0);
        CHECK(strcmp(mbox_songs[i].name, "Jingle Bells") != 0);
        CHECK(strcmp(mbox_songs[i].name, "Canon in D") != 0);
    }

    for (int i = 0; i < MBOX_SONG_COUNT; ++i) {
        const mbox_song_t *s = &mbox_songs[i];
        CHECK(s->name && s->name[0]);
        // 曲名只允许 ASCII 可打印字符(界面使用内置 5x7 像素字体)。
        for (const char *p = s->name; *p; ++p) {
            CHECK(*p >= 0x20 && *p < 0x7F);
        }
        // 曲名在像素标题区(最多两行、每行 ≤18 字符)内必须放得下。
        char lines[2][MBOX_TITLE_LINE_MAX + 1];
        const int nl = mbox_px_wrap_title(s->name, lines);
        CHECK(nl >= 1 && nl <= 2);
        for (int li = 0; li < nl; ++li) {
            CHECK(strlen(lines[li]) <= MBOX_TITLE_LINE_MAX);
            CHECK(mbox_px_text_width(lines[li]) <= MBOX_SCENE_W - 12);
        }
        CHECK(s->bpm >= 60 && s->bpm <= 180);
        CHECK(s->notes != NULL && s->count > 0);
        CHECK(s->total_ticks > 0);

        uint32_t ticks = 0;
        for (uint16_t j = 0; j < s->count; ++j) {
            const mbox_note_t *n = &s->notes[j];
            CHECK(n->note == MBOX_NOTE_REST || n->note <= 127);
            CHECK(n->ticks > 0 && n->ticks <= 128);
            for (unsigned c = 0; c < MBOX_CHORD_MAX; ++c) {
                CHECK(n->chord[c] == MBOX_NOTE_REST || n->chord[c] <= 127);
                // 空位统一填 REST,和弦音不得排在空位之后。
                if (c > 0 && n->chord[c - 1] == MBOX_NOTE_REST) {
                    CHECK(n->chord[c] == MBOX_NOTE_REST);
                }
            }
            ticks += n->ticks;
        }
        CHECK(ticks == s->total_ticks);

        // 单曲时长 10..180 s,且不短于 8 s(避免误写一个 tick 的"空曲")。
        const int sec = (int)((uint64_t)s->total_ticks * 60u / ((uint64_t)s->bpm * 16u));
        CHECK(sec >= 8 && sec <= 180);
        // 每首曲目都应以有音高的音符开始(首个音符不是休止符)。
        CHECK(s->notes[0].note != MBOX_NOTE_REST);
    }

    // Silent Night 对齐参考:高八度 "G A G E / G A G E",总时值/节拍/低音和弦一致。
    {
        static const uint8_t k_sn[] = { 79, 81, 79, 76, 79, 81, 79, 76 };
        const mbox_song_t *s = &mbox_songs[0];
        CHECK(s->bpm == 120);
        CHECK(s->count == 47);
        CHECK(s->total_ticks == 1136);
        for (size_t i = 0; i < sizeof(k_sn); ++i) CHECK(s->notes[i].note == k_sn[i]);
        // 首步 G 配 C4+G4;第 11 步 D 配 G3+D4+F4;最后是 1 s 休止加 C4+G4 和弦。
        CHECK(s->notes[0].ticks == 24);
        CHECK(s->notes[0].chord[0] == 60 && s->notes[0].chord[1] == 67);
        CHECK(s->notes[0].chord[2] == MBOX_NOTE_REST);
        CHECK(s->notes[10].chord[0] == 55 && s->notes[10].chord[1] == 62 &&
              s->notes[10].chord[2] == 65);
        CHECK(s->notes[46].note == MBOX_NOTE_REST && s->notes[46].ticks == 32);
        CHECK(s->notes[46].chord[0] == 60 && s->notes[46].chord[1] == 67);
        CHECK(s->notes[46].chord[2] == MBOX_NOTE_REST);
    }
    // O Christmas Tree 对齐 John Chambers OTannenbaum_G:A 段完整重复一次,
    // B 段前有八分休止 + D 拾取音,最后再回到 A 段;全曲 16 小节。
    {
        const mbox_song_t *s = &mbox_songs[2];
        CHECK(s->bpm == 108);
        CHECK(s->count == 62);
        CHECK(s->total_ticks == 768);
        for (size_t i = 0; i < 15; ++i) {
            CHECK(s->notes[i].note == s->notes[15 + i].note);
            CHECK(s->notes[i].ticks == s->notes[15 + i].ticks);
        }
        CHECK(s->notes[30].note == MBOX_NOTE_REST && s->notes[30].ticks == 8);
        CHECK(s->notes[31].note == 79 && s->notes[31].ticks == 8);
        CHECK(s->notes[32].note == 79 && s->notes[32].ticks == 8);
        CHECK(s->notes[61].note == 72);
    }
    // We Wish You a Merry Christmas 对齐 Milwaukee Irish Fest 的 16 小节谱:
    // 单个开头 D 拾取音,开头四小节不额外重复,末尾保留 "G4 D2"。
    {
        const mbox_song_t *s = &mbox_songs[3];
        CHECK(s->bpm == 140);
        CHECK(s->count == 54);
        CHECK(s->total_ticks == 784);
        CHECK(s->notes[0].note == 67 && s->notes[0].ticks == 16);
        // 第 13 小节 "B2 A2 GG": A 是四分音符,不是两个八分音符。
        CHECK(s->notes[41].note == 76 && s->notes[41].ticks == 16);
        CHECK(s->notes[42].note == 74 && s->notes[42].ticks == 16);
        CHECK(s->notes[43].note == 72 && s->notes[43].ticks == 8);
        CHECK(s->notes[44].note == 72 && s->notes[44].ticks == 8);
        // 末小节 "G4 D2": G 二分 + D 四分。
        CHECK(s->notes[52].note == 72 && s->notes[52].ticks == 32);
        CHECK(s->notes[53].note == 67 && s->notes[53].ticks == 16);
    }
    // 其余曲目同样整体上移一个八度:Twinkle 开头 "C C G G A A G" (C5=72)。
    {
        static const uint8_t k_tt[] = { 72, 72, 79, 79, 81, 81, 79 };
        const mbox_song_t *s = &mbox_songs[4];
        CHECK(s->count >= sizeof(k_tt));
        for (size_t i = 0; i < sizeof(k_tt); ++i) CHECK(s->notes[i].note == k_tt[i]);
    }

    printf("test_mbox_songs: PASS\n");
    return 0;
}
