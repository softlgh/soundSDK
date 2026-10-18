/**
 * main_esp32.c — ESP32-S3 独立哭声检测固件入口
 *
 * ESP-IDF 的 main_task 调用 app_main() (不支持标准 main)。
 * 复用公共入口 cry_detect_mic_main(), 引擎为 esp-dl (v7 模型)。
 *
 * 模型 cry_detect_v7_distill_0.6.espdl 以 C 数组嵌入 flash rodata
 * (model_espdl_embedded.c, 由 _embed_espdl.py 生成), esp-dl 直接从
 * flash XIP 读权重, 不占 PSRAM, 不需要 spiffs 分区。
 */

#include "esp_log.h"
#include "esp_task_wdt.h"

/* 公共麦克风模式入口 (c/main_mic.c) */
extern int cry_detect_mic_main(int argc, char **argv);

static const char *TAG = "cry_detect";

void app_main(void)
{
    /* 模拟命令行: cry_detect -e espdl */
    char *argv[] = { "cry_detect", "-e", "espdl" };

    /* 推理线程在 CPU1 连续占用约 600ms/帧, 会让 IDLE1 看门狗超时并每 5 秒
     * 打印 backtrace, 反而拖慢推理。独立设备无边看门狗需求, 直接停用。 */
    esp_task_wdt_deinit();

    ESP_LOGI(TAG, "Starting cry detection...");
    cry_detect_mic_main(3, argv);

    ESP_LOGE(TAG, "cry_detect_mic_main returned unexpectedly");
}
