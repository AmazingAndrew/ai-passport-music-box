// main/mbox_player.c
#include "mbox_player.h"

#include <string.h>

#define TAIL_MS 1400u
// 音符触发后让模态自然衰减约 2 s,而不是在音符时值 88% 处硬切;
// 这样相邻音符的余韵会自然叠加,听感接近真实八音盒的金属簧片。
#define RING_MS 2000u
#define RESUME_LEAD_MS 50u

// 参考 window-of-winter-snow:有低音和弦的旋律音重音 1.08,无和弦 0.90。
#define ACCENT_CHORD_Q8 276u
#define ACCENT_SINGLE_Q8 230u

// 参考项目的指数衰减随音符时值变化;这里按实际时值选预计算的衰减档位。
static uint8_t melody_decay_level(uint32_t duration_ms)
{
    if (duration_ms <= 350u) return MBOX_SYNTH_LEVEL_MELODY_SHORT;
    if (duration_ms <= 600u) return MBOX_SYNTH_LEVEL_MELODY_MEDIUM;
    if (duration_ms <= 850u) return MBOX_SYNTH_LEVEL_MELODY_LONG;
    return MBOX_SYNTH_LEVEL_MELODY_HOLD;
}

static uint8_t bass_decay_level(uint32_t duration_ms)
{
    if (duration_ms <= 350u) return MBOX_SYNTH_LEVEL_BASS_SHORT;
    if (duration_ms <= 600u) return MBOX_SYNTH_LEVEL_BASS_MEDIUM;
    return MBOX_SYNTH_LEVEL_BASS_LONG;
}

static uint32_t note_slot_samples(const mbox_player_t *p, const mbox_note_t *n)
{
    uint32_t slot = (uint32_t)(((uint64_t)n->ticks * (uint64_t)p->samples_per_tick_q8) >> 8);
    return slot > 0 ? slot : 1u;
}

static void load_next(mbox_player_t *p)
{
    const mbox_song_t *song = p->song;
    if (!song || p->next_index >= song->count) {
        p->in_tail = true;
        p->position_q8 = p->total_q8;
        p->tail_left = (uint32_t)p->sample_rate * TAIL_MS / 1000u;
        p->current_note = MBOX_NOTE_REST;
        p->note_left = 0;
        return;
    }
    const mbox_note_t *n = &song->notes[p->next_index++];
    const uint32_t slot = note_slot_samples(p, n);
    p->current_note = n->note;
    p->note_left = slot;
    const uint32_t gate = (uint32_t)p->sample_rate * RING_MS / 1000u;
    const uint32_t gate_samples = gate > 0 ? gate : 1u;
    const uint32_t duration_ms = p->sample_rate > 0
                                     ? (uint32_t)(((uint64_t)slot * 1000u) / p->sample_rate)
                                     : 0u;
    const bool has_chord = n->chord[0] != MBOX_NOTE_REST;

    // 参考项目先铺和弦低音,再触发旋律;低音没有随机力度、起音 12 ms。
    for (unsigned i = 0; i < MBOX_CHORD_MAX; ++i) {
        const uint8_t bass = n->chord[i];
        if (bass == MBOX_NOTE_REST) continue;
        mbox_synth_note_on_ex(&p->synth, bass, gate_samples,
                              bass_decay_level(duration_ms), true, 256u);
    }
    if (n->note != MBOX_NOTE_REST) {
        mbox_synth_note_on_ex(&p->synth, n->note, gate_samples,
                              melody_decay_level(duration_ms), false,
                              has_chord ? ACCENT_CHORD_Q8 : ACCENT_SINGLE_Q8);
    }
}

void mbox_player_init(mbox_player_t *p, uint16_t sample_rate)
{
    if (!p) return;
    memset(p, 0, sizeof(*p));
    p->sample_rate = sample_rate;
    p->state = MBOX_PLAY_IDLE;
    mbox_synth_init(&p->synth);
}

void mbox_player_select(mbox_player_t *p, const mbox_song_t *song)
{
    if (!p) return;
    p->song = song;
    p->state = MBOX_PLAY_IDLE;
    p->next_index = 0;
    p->note_left = 0;
    p->position_q8 = 0;
    p->total_q8 = 0;
    p->in_tail = false;
    p->tail_left = 0;
    p->current_note = MBOX_NOTE_REST;
    if (song && song->bpm > 0) {
        // 每 tick 采样数 = sr * 60 / (bpm * ticks_per_beat),Q8 定点。
        p->samples_per_tick_q8 = (uint32_t)((uint64_t)60u * p->sample_rate * 256u /
                                            ((uint64_t)song->bpm * MBOX_TICKS_PER_BEAT));
        p->total_q8 = (uint64_t)song->total_ticks * p->samples_per_tick_q8;
    } else {
        p->samples_per_tick_q8 = 0;
    }
    mbox_synth_reset(&p->synth);
}

bool mbox_player_start(mbox_player_t *p)
{
    if (!p || !p->song || p->song->count == 0) return false;
    mbox_synth_reset(&p->synth);
    p->state = MBOX_PLAY_PLAYING;
    p->next_index = 0;
    p->note_left = 0;
    p->position_q8 = 0;
    p->in_tail = false;
    p->tail_left = 0;
    p->current_note = MBOX_NOTE_REST;
    load_next(p);
    return true;
}

void mbox_player_stop(mbox_player_t *p)
{
    if (!p) return;
    p->state = MBOX_PLAY_IDLE;
    p->next_index = 0;
    p->note_left = 0;
    p->position_q8 = 0;
    p->in_tail = false;
    p->tail_left = 0;
    p->current_note = MBOX_NOTE_REST;
    mbox_synth_reset(&p->synth);
}

void mbox_player_pause(mbox_player_t *p)
{
    if (!p || p->state != MBOX_PLAY_PLAYING) return;
    p->state = MBOX_PLAY_PAUSED;
    // 与参考项目一致:不再触发后续音符,但不调用 release/reset,
    // 已触发的声部与混响按自然衰减走完;进度停在当前位置。
}

void mbox_player_resume(mbox_player_t *p)
{
    if (!p || p->state != MBOX_PLAY_PAUSED) return;
    p->state = MBOX_PLAY_PLAYING;
    if (!p->in_tail) {
        // 暂停中的旧音符不会重触发;跳过错过的剩余时值,留 50 ms 引导后
        // 从下一个音符继续(参考项目 resume 时 nextNoteTime = now + 0.05)。
        if (p->note_left > 0) {
            p->position_q8 += (uint64_t)p->note_left << 8;
            if (p->position_q8 > p->total_q8) p->position_q8 = p->total_q8;
        }
        const uint32_t lead =
            (uint32_t)p->sample_rate * RESUME_LEAD_MS / 1000u;
        p->current_note = MBOX_NOTE_REST;
        p->note_left = lead > 0 ? lead : 1u;
    }
}

uint8_t mbox_player_state(const mbox_player_t *p)
{
    return p ? p->state : MBOX_PLAY_IDLE;
}

bool mbox_player_is_finished(const mbox_player_t *p)
{
    return p && p->state == MBOX_PLAY_FINISHED;
}

uint16_t mbox_player_progress_q16(const mbox_player_t *p)
{
    if (!p || p->total_q8 == 0) return 0;
    if (p->position_q8 >= p->total_q8) return 0xFFFFu;
    return (uint16_t)((p->position_q8 * 65535u) / p->total_q8);
}

static void render_silence(int16_t *out, uint32_t frames)
{
    memset(out, 0, (size_t)frames * sizeof(int16_t));
}

void mbox_player_render(mbox_player_t *p, int16_t *out, uint32_t frames)
{
    if (!out || frames == 0) return;
    if (!p || p->state == MBOX_PLAY_IDLE || p->state == MBOX_PLAY_FINISHED) {
        render_silence(out, frames);
        return;
    }
    if (p->state == MBOX_PLAY_PAUSED) {
        // 余音自然衰减:继续渲染已有声部/混响,不触发新音符、不推进进度。
        mbox_synth_render(&p->synth, out, frames);
        return;
    }

    uint32_t done = 0;
    while (done < frames && p->state == MBOX_PLAY_PLAYING) {
        if (p->in_tail) {
            if (!mbox_synth_ringing(&p->synth) || p->tail_left == 0) {
                p->state = MBOX_PLAY_FINISHED;
                break;
            }
            uint32_t n = frames - done;
            if (n > p->tail_left) n = p->tail_left;
            mbox_synth_render(&p->synth, out + done, n);
            p->tail_left -= n;
            done += n;
            continue;
        }
        if (p->note_left == 0) {
            load_next(p);
            continue;
        }
        uint32_t n = frames - done;
        if (n > p->note_left) n = p->note_left;
        mbox_synth_render(&p->synth, out + done, n);
        done += n;
        p->note_left -= n;
        p->position_q8 += (uint64_t)n << 8;
        if (p->position_q8 > p->total_q8) p->position_q8 = p->total_q8;
    }
    if (done < frames) render_silence(out + done, frames - done);
}
