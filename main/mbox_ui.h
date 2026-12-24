// main/mbox_ui.h
// 八音盒播放页:把 mbox_scene 的 120x160 像素场景放大 2 倍铺满 240x320 圆角屏。
// 所有函数必须在持有 bsp_lvgl_lock() 的上下文中调用。
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "mbox_scene.h"

// 创建并加载播放页(只创建一次)。
void mbox_ui_create(void);
void mbox_ui_destroy(void);

// 由应用主循环周期调用(dt = 距上次调用的毫秒数)。内部推进场景动画并重绘。
void mbox_ui_update(const mbox_ui_model_t *model, uint32_t dt_ms);

// 上发条瞬间的闪光/火花。
void mbox_ui_flash_wind(void);

// 屏幕物理尺寸与圆角(1 逻辑像素 = 2 LCD 像素;圆角 30 px = 15 逻辑像素)。
#define MBOX_UI_W 240
#define MBOX_UI_H 320
#define MBOX_UI_CORNER_R 30
