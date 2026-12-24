// main/main.c —— AI Passport 八音盒入口。
//
// 只做硬件初始化与错误处理,其余全部交给 mbox_app:
//   * 显示 / LVGL 是唯一必需的初始化;失败时打印引脚提示后退出。
//   * I2C 失败只告警:电量/体感会各自降级,按键与播放仍可用。
//   * 音频、体感、电量均在各自 worker task 里初始化,不在按键回调或 LVGL 锁里做。
#include "bsp_display.h"
#include "bsp_i2c.h"
#include "bsp_pins.h"
#include "esp_err.h"
#include "esp_log.h"
#include "mbox_app.h"

static const char *TAG = "main";

void app_main(void)
{
    ESP_LOGI(TAG, "AI Passport 八音盒启动");

    esp_err_t err = bsp_i2c_init();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "共享 I2C 总线初始化失败: %s", esp_err_to_name(err));
    }

    err = bsp_display_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "显示初始化失败: %s(检查 SPI 接线 MOSI=%d SCLK=%d CS=%d DC=%d BL=%d)",
                 esp_err_to_name(err), BSP_LCD_MOSI, BSP_LCD_SCLK, BSP_LCD_CS, BSP_LCD_DC,
                 BSP_LCD_BL);
        return;
    }
    if (!bsp_lvgl_init()) {
        ESP_LOGE(TAG, "LVGL 初始化失败");
        return;
    }

    mbox_app_start();
}
