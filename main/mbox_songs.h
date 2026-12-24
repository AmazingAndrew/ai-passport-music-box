// main/mbox_songs.h
// 曲库表:每首曲子是一串 {MIDI 音高, 时长 tick, 低音和弦}。tick 单位 =
// 1/64 全音符,四分音符 = 16 tick,因此附点/十六分/三十二分音符都是整数。
// 旋律音高已整体移到八音盒高八度音区;和弦为实际音高的低音/伴奏音。
#pragma once

#include <stdint.h>

#define MBOX_TICKS_PER_BEAT 16u // 四分音符
#define MBOX_NOTE_REST 0xFF     // note/chord 字段的休止符标记
#define MBOX_CHORD_MAX 3u       // 同一拍最多 3 个低音/和弦音

typedef struct {
    uint8_t note;             // MIDI note 0..127,或 MBOX_NOTE_REST
    uint8_t ticks;            // 以 1/64 全音符为单位
    uint8_t chord[MBOX_CHORD_MAX]; // 同时触发的低音 MIDI,空位为 MBOX_NOTE_REST
} mbox_note_t;

typedef struct {
    const char *name;
    uint16_t bpm;
    const mbox_note_t *notes;
    uint16_t count;
    uint16_t total_ticks;
} mbox_song_t;

#define MBOX_SONG_COUNT 6

extern const mbox_song_t mbox_songs[MBOX_SONG_COUNT];
