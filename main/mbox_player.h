// main/mbox_player.h
// 曲谱播放器:把 mbox_song_t 的音符表按 BPM 变成采样流,驱动 mbox_synth_t。
// 纯整数逻辑,无 ESP-IDF/LVGL 依赖,可 host 测试。
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "mbox_songs.h"
#include "mbox_synth.h"

typedef enum {
    MBOX_PLAY_IDLE = 0,
    MBOX_PLAY_PLAYING,
    MBOX_PLAY_PAUSED,
    MBOX_PLAY_FINISHED,
} mbox_play_state_t;

typedef struct {
    uint16_t sample_rate;
    const mbox_song_t *song;
    uint8_t state; // mbox_play_state_t
    uint16_t next_index;
    uint32_t note_left;     // 当前音符剩余采样
    uint32_t samples_per_tick_q8; // Q8
    uint64_t position_q8;   // 已播放采样(Q8)
    uint64_t total_q8;      // 歌曲总采样(Q8)
    uint8_t current_note;   // 当前音符 MIDI 或 MBOX_NOTE_REST
    bool in_tail;
    uint32_t tail_left;
    mbox_synth_t synth;
} mbox_player_t;

void mbox_player_init(mbox_player_t *p, uint16_t sample_rate);

// 选曲并停止当前播放(状态变为 IDLE)。
void mbox_player_select(mbox_player_t *p, const mbox_song_t *song);

// 从曲首开始播放当前选中的曲子。未选曲返回 false。
bool mbox_player_start(mbox_player_t *p);

// 停止并回到曲首(状态 IDLE)。
void mbox_player_stop(mbox_player_t *p);

// 暂停:停止触发后续音符,已发声的余音自然衰减、不快速硬切;进度冻结。
// 仅在 PLAYING 时生效。
void mbox_player_pause(mbox_player_t *p);

// 恢复:约 50 ms 后从下一个音符继续(不重触发暂停中的旧音符),与参考项目
// window-of-winter-snow 的暂停/续播语义一致。仅在 PAUSED 时生效。
void mbox_player_resume(mbox_player_t *p);

uint8_t mbox_player_state(const mbox_player_t *p);
bool mbox_player_is_finished(const mbox_player_t *p);

// 播放进度 0..65535;没有选曲或总长为 0 时返回 0。
uint16_t mbox_player_progress_q16(const mbox_player_t *p);

// 渲染 frames 个采样。IDLE/FINISHED 输出静音;PAUSED 只让已有余音自然衰减,
// 不触发新音符、不推进进度。
void mbox_player_render(mbox_player_t *p, int16_t *out, uint32_t frames);
