// main/mbox_app.h
// 八音盒应用层:任务编排(音频 / 体感 / 电量)、按键与体感统一事件、低功耗息屏。
#pragma once

// 完成显示与 LVGL 初始化后调用:创建界面、启动后台任务并在当前任务里运行主循环。
void mbox_app_start(void);
