<p align="right">
  <strong>简体中文</strong> · <a href="README.en.md">English</a>
</p>

<p align="center">
  <img src="./assets/readme/hero-zh.png" width="100%" alt="AI Passport 八音盒：四套像素主题画面与 AI Passport 设备">
</p>

<p align="center">
  <img src="https://img.shields.io/badge/ESP--IDF-5.5.3-2b6cb0?style=flat-square" alt="ESP-IDF 5.5.3">
  <img src="https://img.shields.io/badge/ESP32--C3-no%20PSRAM-14b8a6?style=flat-square" alt="ESP32-C3，无 PSRAM">
  <a href="LICENSE"><img src="https://img.shields.io/badge/License-MIT-3da639?style=flat-square" alt="MIT License"></a>
</p>

运行在 **FoloToy AI Passport（ESP32-C3）** 上的随身像素八音盒：把雪夜、玻璃雪景球和八音盒机芯装进 240 × 320 圆角屏，离线演奏 6 首经典旋律。无需手机，也无需联网。

## 为什么特别

- **看得见的八音盒**：120 × 160 像素场景以最近邻放大 2 倍铺满屏幕。玻璃雪景球内，圣诞树始终居中，4 件礼物绕树公转，罩内外各有一层雪花；深漆盒体、黄铜机芯窗、冷银滚筒与音梳；上发条时双孔蝶形发条转动并发出棘轮咔嗒声。
- **6 首经典旋律，离线播放**：从 21 秒的《We Wish You a Merry Christmas》到 36.9 秒的《Ode to Joy》，每首曲目搭配不同的季节礼物与盒体镶嵌。
- **4 套圣诞主题**：Silent Night、Candy Cane、Fireside、Aurora；待机或暂停时长按 `UP` / `DOWN` 切换，主题、曲目和音量一起保存到 NVS。
- **上发条，也能摇一摇**：短按 `OK` 续播，最多排队 3 遍；Motion 版明显摇晃即可上发条、轻微倾斜会影响雪花飘落；标准版无 IMU 时照常使用三键。
- **为小硬件克制设计**：无 PSRAM、单块约 38 KB 帧缓冲；播放中不调暗，待机与暂停分阶段调暗、息屏并保留暂停位置；codec 失败时显示 `AUDIO ERROR`，界面与按键仍可用。

## 四套主题

| Silent Night | Candy Cane | Fireside | Aurora |
| --- | --- | --- | --- |
| <img src="./assets/readme/screens/theme-silent-night.png" width="180" alt="Silent Night 主题：深蓝雪夜、木纹盒体、雪人与圣诞树"> | <img src="./assets/readme/screens/theme-candy-cane.png" width="180" alt="Candy Cane 主题：酒红糖果配色、红白条纹盒体、雪橇与礼物"> | <img src="./assets/readme/screens/theme-fireside.png" width="180" alt="Fireside 主题：炉火余烬、暖色砖纹盒体、烛光与礼物"> | <img src="./assets/readme/screens/theme-aurora.png" width="180" alt="Aurora 主题：极光天幕、冰晶盒体、热可可与企鹅"> |
| 深蓝雪夜 · 雪人 · 圣诞树 | 酒红糖果 · 雪橇 · 鹿 | 炉火余烬 · 烛光 · 礼物 | 极光天幕 · 冰晶 · 企鹅 |

## 按键与操作

| 输入 | 待机 | 播放中 | 暂停中 |
| --- | --- | --- | --- |
| `OK` 短按 | 上发条，完整播放当前曲目 | 追加一遍（不打断当前播放，最多排 3 遍） | 从暂停处续播（换曲后从头） |
| `OK` 长按 | — | 暂停并让余音自然衰减，场景定格 | 续播 |
| `UP` / `DOWN` 短按 | 上一首 / 下一首 | 切歌并立即播放新曲 | 切歌（续播时从头播放） |
| `UP` / `DOWN` 长按 | 切换下一套 / 上一套主题 | 音量 +10% / -10%（`VOL nn%`） | 切换下一套 / 上一套主题 |
| 摇一摇（Motion 版） | 上发条播放 | 追加一遍 | —（不自动续播） |

补充行为：

- 上发条时状态行显示 `WOUND +1`，发条把手转动 600 ms，并播放 480 ms 的棘轮咔嗒音效；切歌与曲终自动续播不触发这些反馈。
- 手动暂停（长按 `OK`）后摇一摇不会自动上发条续播，只能短按 `OK` 或长按 `OK` 恢复。摇晃阈值按刻意摇动标定（约 0.79 g 连续两次或 1.10 g 单次）；每次摇晃上发条后 3 秒内不能再次摇晃上发条。
- 面板会显示电量，暂停时不额外叠加电量卡片。
- 主题切换时状态行显示 `THEME: <名称>`；音量范围 0–100%，默认 70%，提示停留 1.5 秒。
- 待机 45 秒背光降至 20%，120 秒息屏；暂停 45 秒调暗、120 秒息屏但保留暂停位置，唤醒后按 `OK` 可从原位续播。
- 息屏时任意键或明显摇晃可唤醒，唤醒按键被消费，不会顺带触发播放；亮度恢复后该输入照常生效（手动暂停中摇晃只唤醒屏幕，不会续播）。

## 内置曲目

6 首经典旋律的音符表由 `tools/gen_mbox_songs.py` 生成。旋律整体上移一个八度到八音盒音区。

| # | 曲目 | BPM | 时长 |
| --- | --- | --- | --- |
| 1 | Silent Night | 120 | 35.5 s |
| 2 | Deck the Halls | 120 | 32.0 s |
| 3 | O Christmas Tree | 108 | 26.7 s |
| 4 | We Wish You a Merry Christmas | 140 | 21.0 s |
| 5 | Twinkle Twinkle | 108 | 26.7 s |
| 6 | Ode to Joy | 104 | 36.9 s |

## 快速开始

### 在 FoloToy 社区安装（推荐）

前往中文社区玩法页，按页面指引直接安装到 AI Passport，无需搭建本地开发环境：

**中文版：** https://ai-passport.folotoy.cn/plays/3674/

### 本地编译与手动刷入

需要 **ESP-IDF 5.5.3**，目标芯片 **ESP32-C3**（8 MB Flash，无 PSRAM）。

```bash
idf.py set-target esp32c3
idf.py build
# 校验并生成可写入 0x0 的合并镜像
./tools/validate.sh --firmware
```

合并镜像输出到 `build/FoloToy-AI-Passport-full.bin`。写入设备：

```bash
esptool.py --chip esp32c3 -p <PORT> write_flash 0x0 build/FoloToy-AI-Passport-full.bin
```

> 将 `<PORT>` 替换为实际串口（如 macOS 的 `/dev/cu.usbmodem*` 或 Linux 的 `/dev/ttyACM0`）。

## 实现概览

<details>
<summary><strong>画面、音频与状态管理</strong></summary>

- **渲染**：`main/mbox_scene.c` 在 120 × 160 逻辑分辨率、5 × 7 像素字体下渲染 RGB565 帧缓冲；`main/mbox_ui.c` 用 LVGL image 以 2× 最近邻放大到 240 × 320，仅保留约 38 KB 帧缓冲。标题安全带（y < 40）只放标题与星点，天空渐变按 4 px 一组展开；暂停且模型未变化时跳过整帧重绘。
- **场景动效**：播放时转台亮珠绕行、礼物公转；机芯窗内冷银滚筒拨针横移、音梳颤动、黄铜齿轮反向旋转；双孔蝶形发条只在 600 ms 上发条反馈内转动一圈（约 90°/270° 处压缩为 1 px 厚竖边），普通播放时保持正向。6 首曲目 × 4 主题下圣诞树均居中，4 件礼物轨道保持在裁剪圆内。
- **音频合成**：`main/mbox_synth.c` 以 3 个阻尼模态（基音 + 2.002 失谐泛音 + 2.756 金属 tine）、按音符时值选择的 7 档衰减、低音和弦音色（12 ms 起音、无 tine、0.375 幅度）、三梳状短混响、压缩与平滑饱和还原八音盒音色；暂停时余音自然衰减，恢复后留 50 ms 从下一音符续播。`main/mbox_wind.c` 以 16 kHz 定点合成上发条棘轮音效：480 ms 一圈、每 40 ms 一齿共 12 齿，末齿落锁加强，并经过 1.51/−0.917 金属谐振器叠加到播放流。无进度条，只显示曲名、状态与电量。
- **控制与持久化**：`main/mbox_control.c` 管理上发条续播队列、暂停/续播、切歌、长按主题/音量与曲终；`main/mbox_session.h` 管理省电分级、电量轮询（亮屏 2 s / 息屏 10 s）与 NVS 迁移（schema v4，兼容 v1/v2/v3；旧曲目索引逐版本映射，已删除曲目回落第 1 首）。
- **体感**：`main/mbox_motion.c` 做握持校准与低通滤波；息屏期间仍以 25 ms 采样。摇一摇按刻意摇动标定（约 0.79 g 双样本 / 1.10 g 单样本，上发条后 3 秒内不再响应摇晃），手动暂停中不触发；QMI8658A 的 Wake on Motion 中断未启用（现有 BSP 只走 I2C 轮询，且未确认 INT 引脚接线）。
- **界面语言**：屏幕文案为英文，不依赖中文字库。

</details>

<details>
<summary><strong>目录结构</strong></summary>

| 路径 | 用途 |
| --- | --- |
| `main/main.c` | 入口：I2C、显示/LVGL 初始化后交给 `mbox_app_start()` |
| `main/mbox_app.c` | 输入队列、状态机胶水、音频/体感/电量任务、省电策略、NVS |
| `main/mbox_ui.c` | LVGL 图像层：120×160 场景 2× 放大到 240×320 |
| `main/mbox_control.c` | 纯逻辑控制状态机 |
| `main/mbox_session.h` | 纯逻辑会话策略：省电分级、电量轮询节奏、NVS 曲目迁移 |
| `main/mbox_player.c`、`main/mbox_synth.c`、`main/mbox_tables.h` | 曲谱播放器与合成器 |
| `main/mbox_songs.c` | 生成的曲目表（6 首） |
| `main/mbox_scene.c`、`main/mbox_scene.h` | 像素场景渲染、5×7 字体、4 套主题与布局常量 |
| `main/mbox_snow.c`、`main/mbox_snow.h` | 玻璃罩内雪花模拟 |
| `main/mbox_motion.c` | 体感滤波与摇一摇/风力判定 |
| `main/mbox_wind.c`、`main/mbox_wind.h` | 上发条棘轮音效合成（纯整数、可 host 测试） |
| `tools/gen_mbox_songs.py`、`tools/gen_mbox_tables.py` | 曲目表与合成表生成器 |
| `assets/readme/` | 本 README 使用的封面与主题截图（含可编辑 SVG 源文件） |

</details>

## 许可

[MIT License](LICENSE) © 2026 FoloToy
