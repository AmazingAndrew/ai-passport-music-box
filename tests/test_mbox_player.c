// tests/test_mbox_player.c —— 曲谱播放器:整曲时长、暂停/恢复/停止、进度与静音输出。
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mbox_player.h"
#include "mbox_songs.h"

#define CHECK(cond)                                                                  \
    do {                                                                             \
        if (!(cond)) {                                                               \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            return 1;                                                                \
        }                                                                            \
    } while (0)

#define SR 16000u
#define CHUNK 1024u
#define LIMIT_CAP 32400

static int16_t chunk[CHUNK];

// 以 1024 采样块渲染整曲,返回总采样数(含末尾混响尾音);同时检查幅度上限。
static int render_song(mbox_player_t *p, uint32_t max_samples)
{
    uint32_t total = 0;
    while (!mbox_player_is_finished(p) && total < max_samples) {
        mbox_player_render(p, chunk, CHUNK);
        for (uint32_t i = 0; i < CHUNK; ++i) {
            if (chunk[i] > LIMIT_CAP || chunk[i] < -LIMIT_CAP) {
                fprintf(stderr, "player: sample %d exceeds cap\n", chunk[i]);
                return -1;
            }
        }
        total += CHUNK;
    }
    return mbox_player_is_finished(p) ? (int)total : -1;
}

int main(void)
{
    mbox_player_t p;
    mbox_player_init(&p, SR);
    CHECK(mbox_player_state(&p) == MBOX_PLAY_IDLE);
    CHECK(mbox_player_progress_q16(&p) == 0);
    CHECK(!mbox_player_start(&p)); // 未选曲不能起播
    // IDLE 状态渲染全 0。
    mbox_player_render(&p, chunk, CHUNK);
    for (uint32_t i = 0; i < CHUNK; ++i) CHECK(chunk[i] == 0);

    // --- 整曲时长:Silent Night(1136 ticks @120 bpm → 35.5 s,对齐参考)+ 尾音 ---
    mbox_player_select(&p, &mbox_songs[0]);
    CHECK(mbox_player_start(&p));
    CHECK(mbox_player_state(&p) == MBOX_PLAY_PLAYING);
    CHECK(mbox_player_progress_q16(&p) == 0);
    CHECK(mbox_songs[0].bpm == 120 && mbox_songs[0].total_ticks == 1136);
    const int expect_samples =
        (int)((uint64_t)mbox_songs[0].total_ticks * 60u * SR /
              ((uint64_t)mbox_songs[0].bpm * MBOX_TICKS_PER_BEAT));
    const int got = render_song(&p, 45u * SR);
    CHECK(got > 0);
    CHECK(got >= expect_samples && got <= expect_samples + (int)(1.5f * SR));
    CHECK(mbox_player_is_finished(&p));
    CHECK(mbox_player_progress_q16(&p) == 0xFFFFu);
    // 曲终后输出静音。
    mbox_player_render(&p, chunk, CHUNK);
    for (uint32_t i = 0; i < CHUNK; ++i) CHECK(chunk[i] == 0);

    // --- 进度单调推进;曲终后 render 仍为静音 ---
    mbox_player_start(&p);
    CHECK(mbox_player_progress_q16(&p) == 0);
    mbox_player_render(&p, chunk, CHUNK);
    const uint16_t p1 = mbox_player_progress_q16(&p);
    mbox_player_render(&p, chunk, CHUNK);
    const uint16_t p2 = mbox_player_progress_q16(&p);
    CHECK(p1 > 0 && p2 > p1);
    // 进度推进速率按本曲总采样数(1136 ticks @120 bpm = 35.5 s)计算。
    CHECK(abs((int)p1 - (int)(CHUNK * 65535u / (uint32_t)expect_samples)) < 8);

    // --- 暂停:冻结进度、余音自然衰减(不硬切/不 128 采样淡出),恢复从下一音符继续 ---
    mbox_player_render(&p, chunk, CHUNK); // 让声部处于发声状态
    mbox_player_pause(&p);
    CHECK(mbox_player_state(&p) == MBOX_PLAY_PAUSED);
    const uint16_t paused_progress = mbox_player_progress_q16(&p);
    mbox_player_render(&p, chunk, CHUNK);
    // 暂停后的第一个块仍能听到完整自然余韵,不是 128 采样快速淡出。
    bool any_sound = false;
    for (uint32_t i = 0; i < CHUNK; ++i) {
        if (chunk[i] != 0) any_sound = true;
    }
    CHECK(any_sound);
    CHECK(mbox_player_progress_q16(&p) == paused_progress); // 暂停期间再渲染也不推进
    // 持续暂停 3.5 s:声部与混响自然走完,期间进度始终冻结。
    for (int i = 0; i < 56; ++i) {
        mbox_player_render(&p, chunk, CHUNK);
        CHECK(mbox_player_progress_q16(&p) == paused_progress);
    }
    for (uint32_t i = 0; i < CHUNK; ++i) CHECK(chunk[i] == 0);
    // 恢复:50 ms 引导后从下一个音符继续(不重触发暂停中的旧音符)。
    mbox_player_resume(&p);
    CHECK(mbox_player_state(&p) == MBOX_PLAY_PLAYING);
    mbox_player_render(&p, chunk, CHUNK);
    CHECK(mbox_player_progress_q16(&p) > paused_progress);
    any_sound = false;
    for (uint32_t i = 0; i < CHUNK; ++i) {
        if (chunk[i] != 0) any_sound = true;
    }
    CHECK(any_sound);

    // --- 停止:回到曲首/IDLE,渲染静音 ---
    mbox_player_stop(&p);
    CHECK(mbox_player_state(&p) == MBOX_PLAY_IDLE);
    CHECK(mbox_player_progress_q16(&p) == 0);
    CHECK(!mbox_player_is_finished(&p));
    mbox_player_render(&p, chunk, CHUNK);
    for (uint32_t i = 0; i < CHUNK; ++i) CHECK(chunk[i] == 0);

    // --- 换曲并重复整曲渲染:Deck the Halls(1024 ticks @120 bpm) ---
    mbox_player_select(&p, &mbox_songs[1]);
    CHECK(strcmp(p.song->name, "Deck the Halls") == 0);
    CHECK(mbox_player_start(&p));
    const int expect_sn = (int)((uint64_t)1024u * 60u * SR / (120u * MBOX_TICKS_PER_BEAT));
    const int got_sn = render_song(&p, 60u * SR);
    CHECK(got_sn > 0);
    CHECK(got_sn >= expect_sn && got_sn <= expect_sn + (int)(1.5f * SR));

    // --- 播放中重新 select → 回到 IDLE、进度清零 ---
    mbox_player_start(&p);
    mbox_player_render(&p, chunk, CHUNK);
    CHECK(mbox_player_progress_q16(&p) > 0);
    mbox_player_select(&p, &mbox_songs[2]);
    CHECK(mbox_player_state(&p) == MBOX_PLAY_IDLE);
    CHECK(mbox_player_progress_q16(&p) == 0);
    mbox_player_render(&p, chunk, CHUNK);
    for (uint32_t i = 0; i < CHUNK; ++i) CHECK(chunk[i] == 0);

    // --- 每首曲目都能在各自理论时长 + 1.5 s 内播完,不越幅 ---
    for (int i = 0; i < MBOX_SONG_COUNT; ++i) {
        const mbox_song_t *s = &mbox_songs[i];
        mbox_player_select(&p, s);
        CHECK(mbox_player_start(&p));
        const uint64_t exact = (uint64_t)s->total_ticks * 60u * SR /
                               ((uint64_t)s->bpm * MBOX_TICKS_PER_BEAT);
        const uint32_t cap = (uint32_t)(exact + 2u * SR);
        const int n = render_song(&p, cap);
        if (n < 0) {
            fprintf(stderr, "player: song %d (%s) did not finish within cap\n", i, s->name);
            return 1;
        }
        if ((uint64_t)n + 16u < exact || (uint64_t)n > exact + (uint64_t)(1.5 * SR)) {
            fprintf(stderr, "player: song %d duration %d vs exact %llu\n", i, n,
                    (unsigned long long)exact);
            return 1;
        }
    }

    // --- 无效操作是安全的:暂停 IDLE/PAUSED、恢复 IDLE ---
    mbox_player_stop(&p);
    mbox_player_pause(&p);
    CHECK(mbox_player_state(&p) == MBOX_PLAY_IDLE);
    mbox_player_resume(&p);
    CHECK(mbox_player_state(&p) == MBOX_PLAY_IDLE);
    // 空指针防御。
    mbox_player_init(NULL, SR);
    mbox_player_select(NULL, &mbox_songs[0]);
    CHECK(!mbox_player_start(NULL));
    mbox_player_stop(NULL);
    mbox_player_pause(NULL);
    mbox_player_resume(NULL);
    CHECK(mbox_player_state(NULL) == MBOX_PLAY_IDLE);
    CHECK(!mbox_player_is_finished(NULL));
    CHECK(mbox_player_progress_q16(NULL) == 0);
    mbox_player_render(NULL, chunk, 16);
    mbox_player_render(&p, NULL, 16);

    printf("test_mbox_player: PASS\n");
    return 0;
}
