// main/mbox_control.c
#include "mbox_control.h"

#include "mbox_scene.h"
#include "mbox_songs.h"

static mbox_action_t action_none(void)
{
    mbox_action_t a = { .kind = MBOX_ACT_NONE, .song_index = 0, .theme = 0, .volume = 0,
                        .wound = false };
    return a;
}

static mbox_action_t action_for(const mbox_control_t *c, mbox_act_kind_t kind)
{
    mbox_action_t a = {
        .kind = kind,
        .song_index = c->song_index,
        .theme = c->theme,
        .volume = c->volume,
        .wound = false,
    };
    return a;
}

static mbox_action_t wound_action(const mbox_control_t *c, mbox_act_kind_t kind)
{
    mbox_action_t a = action_for(c, kind);
    a.wound = true;
    return a;
}

void mbox_control_init(mbox_control_t *c, uint8_t song_index, uint8_t volume)
{
    if (!c) return;
    c->state = MBOX_ST_IDLE;
    c->song_index = song_index < MBOX_SONG_COUNT ? song_index : 0;
    c->volume = volume <= 100 ? volume : 70;
    c->theme = 0;
    c->queued_repeats = 0;
    c->restart_on_resume = false;
}

static void step_song(mbox_control_t *c, int delta)
{
    int idx = (int)c->song_index + delta;
    const int count = MBOX_SONG_COUNT;
    if (idx < 0) idx += count;
    if (idx >= count) idx -= count;
    c->song_index = (uint8_t)idx;
}

static void step_theme(mbox_control_t *c, int delta)
{
    int t = (int)c->theme + delta;
    const int count = MBOX_THEME_COUNT;
    if (t < 0) t += count;
    if (t >= count) t -= count;
    c->theme = (uint8_t)t;
}

static mbox_action_t step_volume(mbox_control_t *c, int delta)
{
    int v = (int)c->volume + delta * (int)MBOX_VOLUME_STEP;
    if (v < 0) v = 0;
    if (v > 100) v = 100;
    c->volume = (uint8_t)v;
    return action_for(c, MBOX_ACT_VOLUME);
}

static mbox_action_t wind(mbox_control_t *c)
{
    if (c->state == MBOX_ST_PLAYING) {
        // 播放中上发条不重播,只追加一遍;当前曲目继续播放。
        if (c->queued_repeats < MBOX_REPEAT_MAX) c->queued_repeats++;
        return wound_action(c, MBOX_ACT_WIND);
    }
    if (c->state == MBOX_ST_PAUSED) {
        c->state = MBOX_ST_PLAYING;
        if (c->restart_on_resume) {
            c->restart_on_resume = false;
            c->queued_repeats = 0;
            return wound_action(c, MBOX_ACT_PLAY_FROM_START);
        }
        return wound_action(c, MBOX_ACT_RESUME);
    }
    // 待机:一次发条从曲首完整播放一遍。
    c->state = MBOX_ST_PLAYING;
    c->restart_on_resume = false;
    c->queued_repeats = 0;
    return wound_action(c, MBOX_ACT_PLAY_FROM_START);
}

mbox_action_t mbox_control_handle(mbox_control_t *c, mbox_event_t event)
{
    if (!c) return action_none();

    switch (event) {
    case MBOX_EV_OK_CLICK:
        return wind(c);

    case MBOX_EV_SHAKE:
        // 手动暂停(长按 OK)期间摇晃不自动上发条续播,避免误触;
        // 待机/播放中仍可摇一摇上发条。
        if (c->state == MBOX_ST_PAUSED) return action_none();
        return wind(c);

    case MBOX_EV_OK_LONG:
        if (c->state == MBOX_ST_PLAYING) {
            c->state = MBOX_ST_PAUSED;
            return action_for(c, MBOX_ACT_PAUSE);
        }
        if (c->state == MBOX_ST_PAUSED) {
            c->state = MBOX_ST_PLAYING;
            if (c->restart_on_resume) {
                c->restart_on_resume = false;
                c->queued_repeats = 0;
                return action_for(c, MBOX_ACT_PLAY_FROM_START);
            }
            return action_for(c, MBOX_ACT_RESUME);
        }
        return action_none();

    case MBOX_EV_UP_CLICK:
    case MBOX_EV_DOWN_CLICK: {
        step_song(c, event == MBOX_EV_UP_CLICK ? -1 : 1);
        c->queued_repeats = 0; // 手动换曲清空旧曲的排队遍数
        if (c->state == MBOX_ST_PLAYING) {
            return action_for(c, MBOX_ACT_PLAY_FROM_START);
        }
        if (c->state == MBOX_ST_PAUSED) {
            // 暂停中换曲:保持暂停画面,恢复时从新曲曲首开始。
            c->restart_on_resume = true;
        }
        return action_none();
    }

    case MBOX_EV_UP_LONG:
        if (c->state == MBOX_ST_PLAYING) return step_volume(c, 1);
        step_theme(c, 1);
        return action_for(c, MBOX_ACT_THEME);

    case MBOX_EV_DOWN_LONG:
        if (c->state == MBOX_ST_PLAYING) return step_volume(c, -1);
        step_theme(c, -1);
        return action_for(c, MBOX_ACT_THEME);

    case MBOX_EV_SONG_END:
        if (c->state == MBOX_ST_PLAYING) {
            if (c->queued_repeats > 0) {
                // 之前上过发条:自动接上,再完整播放一遍。
                c->queued_repeats--;
                return action_for(c, MBOX_ACT_PLAY_FROM_START);
            }
            c->state = MBOX_ST_IDLE;
            return action_for(c, MBOX_ACT_STOP);
        }
        return action_none();

    default:
        return action_none();
    }
}
