// main/mbox_ui.c —— mbox_scene(120x160 RGB565) → LVGL image,2x 最近邻铺满 240x320。
#include "mbox_ui.h"

#include <string.h>

#include "lvgl.h"
#include "mbox_control.h"

typedef struct {
    lv_obj_t *scr;
    lv_obj_t *img;
    lv_image_dsc_t dsc;
    uint16_t fb[MBOX_SCENE_W * MBOX_SCENE_H];
    mbox_scene_t scene;
    mbox_ui_model_t last_model;
    bool have_last;
    bool created;
} mb_ui_t;

static mb_ui_t s_ui;

void mbox_ui_create(void)
{
    memset(&s_ui, 0, sizeof(s_ui));

    s_ui.scr = lv_obj_create(NULL);
    lv_obj_remove_flag(s_ui.scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_all(s_ui.scr, 0, 0);
    lv_obj_set_style_border_width(s_ui.scr, 0, 0);
    lv_obj_set_style_radius(s_ui.scr, 0, 0);
    lv_obj_set_style_bg_opa(s_ui.scr, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(s_ui.scr, lv_color_black(), 0);

    // 图像描述符直接指向内部帧缓冲;每次更新后 invalidate 让 LVGL 重新采样。
    s_ui.dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    s_ui.dsc.header.cf = LV_COLOR_FORMAT_RGB565;
    s_ui.dsc.header.w = MBOX_SCENE_W;
    s_ui.dsc.header.h = MBOX_SCENE_H;
    s_ui.dsc.header.stride = MBOX_SCENE_W * 2;
    s_ui.dsc.data_size = sizeof(s_ui.fb);
    s_ui.dsc.data = (const uint8_t *)s_ui.fb;

    s_ui.img = lv_image_create(s_ui.scr);
    lv_obj_set_pos(s_ui.img, 0, 0);
    lv_obj_set_size(s_ui.img, MBOX_UI_W, MBOX_UI_H);
    lv_image_set_src(s_ui.img, &s_ui.dsc);
    lv_image_set_inner_align(s_ui.img, LV_IMAGE_ALIGN_STRETCH);
    lv_image_set_antialias(s_ui.img, false); // 保持像素锐利,也省软件缩放开销

    mbox_scene_init(&s_ui.scene, 0x5EED1234u);
    lv_screen_load(s_ui.scr);
    s_ui.created = true;
}

void mbox_ui_destroy(void)
{
    if (s_ui.scr) {
        lv_obj_delete(s_ui.scr);
        s_ui.scr = NULL;
        s_ui.img = NULL;
    }
    s_ui.created = false;
    memset(&s_ui, 0, sizeof(s_ui));
}

void mbox_ui_flash_wind(void)
{
    if (!s_ui.created) return;
    mbox_scene_flash_wind(&s_ui.scene);
    s_ui.have_last = false; // 强制下一帧重绘闪光
}

static bool paused_frame_static(const mbox_ui_model_t *m)
{
    // 暂停且无闪光时场景完全定格;若模型(除风力外)未变,跳过重绘与
    // 全屏 stretch,避免静止画面持续占用 CPU。
    if (!s_ui.have_last || m->state != MBOX_ST_PAUSED || s_ui.scene.flash_ms != 0) return false;
    const mbox_ui_model_t *p = &s_ui.last_model;
    return m->song_title == p->song_title &&
           m->song_index == p->song_index &&
           m->song_count == p->song_count &&
           m->state == p->state &&
           m->theme == p->theme &&
           m->battery_soc == p->battery_soc &&
           m->audio_ok == p->audio_ok &&
           m->motion_ready == p->motion_ready &&
           m->show_wind == p->show_wind &&
           m->show_theme == p->show_theme &&
           m->volume == p->volume &&
           m->show_volume == p->show_volume;
}

void mbox_ui_update(const mbox_ui_model_t *model, uint32_t dt_ms)
{
    if (!s_ui.created || !model) return;
    mbox_scene_update(&s_ui.scene, model, dt_ms);
    const bool skip = paused_frame_static(model);
    s_ui.last_model = *model;
    s_ui.have_last = true;
    if (skip) return;
    mbox_scene_draw(&s_ui.scene, model, s_ui.fb);
    lv_obj_invalidate(s_ui.img);
}
