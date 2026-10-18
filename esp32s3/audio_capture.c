/**
 * audio_capture.c — 独立音频录音模块实现 (ESP32-S3 平台)
 *
 * 参照小智 NoAudioCodecSimplex 的麦克风配置:
 *   - I2S 标准 (Philips) 模式, 主控
 *   - 16kHz, 32bit 槽, MONO, LEFT, bit_shift
 *   - GPIO: WS=4, SCK=5, DIN=6 (征辰 1.54 TFT WiFi 版板载数字麦克风)
 *   - DMA 6 desc × 240 帧
 *
 * 采集任务从 I2S 读 100ms (1600 采样) 块, 32bit→>>12→int16,
 * 经回调送出, 可选同时保存 WAV 文件。
 */

#include "audio_capture.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "driver/i2s_std.h"
#include "driver/gpio.h"
#include "esp_timer.h"

#define ESP32_MIC_GPIO_SCK   GPIO_NUM_5
#define ESP32_MIC_GPIO_WS    GPIO_NUM_4
#define ESP32_MIC_GPIO_DIN   GPIO_NUM_6

#define ESP32_I2S_PORT       I2S_NUM_1   /* 小智原厂固件用 I2S_NUM_1 接麦克风 */
#define ESP32_DMA_DESC_NUM   6
#define ESP32_DMA_FRAME_NUM  240
#define ESP32_READ_SAMPLES   1600     /* 100ms @ 16kHz, 回调粒度 */
#define ESP32_TASK_STACK     16384
#define ESP32_TASK_PRIO      10

struct audio_capture_s {
    int sample_rate;
    int channel;
    int bit_width;

    audio_capture_cb_t cb;
    void *user_data;

    i2s_chan_handle_t rx_handle;
    TaskHandle_t task;
    SemaphoreHandle_t done_sem;
    volatile int running;

    FILE *save_fp;
    uint32_t save_data_bytes;
};

static void capture_task(void *arg)
{
    audio_capture_t *rec = (audio_capture_t *)arg;
    i2s_chan_config_t chan_cfg;
    i2s_std_config_t std_cfg;
    int32_t *raw;
    int16_t *pcm;
    esp_err_t err;

    /* ── I2S RX 通道: 标准模式主控 ── */
    chan_cfg = (i2s_chan_config_t)I2S_CHANNEL_DEFAULT_CONFIG(ESP32_I2S_PORT,
                                                            I2S_ROLE_MASTER);
    chan_cfg.dma_desc_num = ESP32_DMA_DESC_NUM;
    chan_cfg.dma_frame_num = ESP32_DMA_FRAME_NUM;

    err = i2s_new_channel(&chan_cfg, NULL, &rec->rx_handle);
    if (err != ESP_OK) {
        fprintf(stderr, "[capture] i2s_new_channel failed: 0x%x\n", err);
        goto exit;
    }

    std_cfg = (i2s_std_config_t) {
        .clk_cfg  = I2S_STD_CLK_DEFAULT_CONFIG((uint32_t)rec->sample_rate),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
                        I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = ESP32_MIC_GPIO_SCK,
            .ws   = ESP32_MIC_GPIO_WS,
            .dout = I2S_GPIO_UNUSED,
            .din  = ESP32_MIC_GPIO_DIN,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv   = false,
            },
        },
    };

    err = i2s_channel_init_std_mode(rec->rx_handle, &std_cfg);
    if (err != ESP_OK) {
        fprintf(stderr, "[capture] i2s_channel_init_std_mode failed: 0x%x\n",
                err);
        goto del_channel;
    }

    err = i2s_channel_enable(rec->rx_handle);
    if (err != ESP_OK) {
        fprintf(stderr, "[capture] i2s_channel_enable failed: 0x%x\n", err);
        goto del_channel;
    }

    printf("[capture] I2S mic started: %dHz, WS=%d SCK=%d DIN=%d\n",
           rec->sample_rate, ESP32_MIC_GPIO_WS, ESP32_MIC_GPIO_SCK,
           ESP32_MIC_GPIO_DIN);

    raw = (int32_t *)malloc(ESP32_READ_SAMPLES * sizeof(int32_t));
    pcm = (int16_t *)malloc(ESP32_READ_SAMPLES * sizeof(int16_t));
    if (!raw || !pcm) {
        fprintf(stderr, "[capture] malloc failed\n");
        free(raw);
        free(pcm);
        goto disable;
    }

    /* ── 采集循环 ── */
    while (rec->running) {
        size_t bytes_read = 0;
        int n, i;

        err = i2s_channel_read(rec->rx_handle, raw,
                               ESP32_READ_SAMPLES * sizeof(int32_t),
                               &bytes_read, pdMS_TO_TICKS(1000));
        if (err != ESP_OK || bytes_read == 0)
            continue;

        /* 硬件每帧实际给 2 个 32bit slot: 偶数=左 slot(麦克风数据), 奇数=常数1.
         * 取左 slot -> 得到单通道数据流 (帧率约 16800/s, 时钟分频取整所致) */
        int n_raw = (int)(bytes_read / sizeof(int32_t));
        int n_left = n_raw / 2;
        n = n_left;

        for (i = 0; i < n_left; i++) {
            int32_t v = raw[2 * i] >> 12;   /* 左 slot, 24bit 数据高位右移转 16bit */
            pcm[i] = (v > 32767) ? 32767 : (v < -32768) ? -32768 : (int16_t)v;
        }

        if (rec->cb)
            rec->cb(pcm, n, rec->user_data);

        if (rec->save_fp) {
            fwrite(pcm, sizeof(int16_t), (size_t)n, rec->save_fp);
            rec->save_data_bytes += (uint32_t)n * sizeof(int16_t);
        }
    }

    free(raw);
    free(pcm);

disable:
    i2s_channel_disable(rec->rx_handle);
del_channel:
    i2s_del_channel(rec->rx_handle);
    rec->rx_handle = NULL;
exit:
    printf("[capture] I2S mic stopped\n");
    if (rec->done_sem)
        xSemaphoreGive(rec->done_sem);
    vTaskDelete(NULL);
}

int audio_capture_init(audio_capture_t **recorder,
                       int sample_rate, int channel, int bit_width,
                       int frame_num, int num_per_frame)
{
    audio_capture_t *rec;

    (void)frame_num;
    (void)num_per_frame;   /* ESP32 平台忽略, 用固定 DMA 配置 */

    if (!recorder)
        return -1;

    if (sample_rate != 16000) {
        fprintf(stderr, "[capture] only 16000 Hz supported (got %d)\n",
                sample_rate);
        return -1;
    }
    if (channel != 1) {
        fprintf(stderr, "[capture] only mono supported (got %d)\n", channel);
        return -1;
    }
    if (bit_width != 16) {
        fprintf(stderr, "[capture] only 16-bit supported (got %d)\n",
                bit_width);
        return -1;
    }

    rec = (audio_capture_t *)calloc(1, sizeof(*rec));
    if (!rec)
        return -1;

    rec->sample_rate = sample_rate;
    rec->channel     = channel;
    rec->bit_width   = bit_width;

    *recorder = rec;
    return 0;
}

void audio_capture_release(audio_capture_t *rec)
{
    if (!rec)
        return;

    if (rec->running)
        audio_capture_stop(rec);

    free(rec);
}

int audio_capture_start(audio_capture_t *rec, audio_capture_cb_t cb,
                        void *user_data)
{
    if (!rec || rec->running)
        return -1;

    rec->cb = cb;
    rec->user_data = user_data;
    rec->running = 1;

    rec->done_sem = xSemaphoreCreateBinary();
    if (!rec->done_sem) {
        rec->running = 0;
        fprintf(stderr, "[capture] xSemaphoreCreateBinary failed\n");
        return -2;
    }

    if (xTaskCreate(capture_task, "capture", ESP32_TASK_STACK, rec,
                    ESP32_TASK_PRIO, &rec->task) != pdPASS) {
        vSemaphoreDelete(rec->done_sem);
        rec->done_sem = NULL;
        rec->running = 0;
        fprintf(stderr, "[capture] xTaskCreate failed\n");
        return -3;
    }

    return 0;
}

void audio_capture_stop(audio_capture_t *rec)
{
    if (!rec || !rec->running)
        return;

    rec->running = 0;
    /* 等采集任务退出 (任务自删前 give 信号量) */
    if (rec->done_sem)
        xSemaphoreTake(rec->done_sem, portMAX_DELAY);
    vSemaphoreDelete(rec->done_sem);
    rec->done_sem = NULL;
    rec->task = NULL;

    if (rec->save_fp) {
        uint32_t riff_size = rec->save_data_bytes + 36;
        uint32_t data_size = rec->save_data_bytes;
        fseek(rec->save_fp, 4, SEEK_SET);
        fwrite(&riff_size, 4, 1, rec->save_fp);
        fseek(rec->save_fp, 40, SEEK_SET);
        fwrite(&data_size, 4, 1, rec->save_fp);
        fclose(rec->save_fp);
        rec->save_fp = NULL;
        printf("[capture] saved %u bytes PCM to file\n",
               (unsigned)rec->save_data_bytes);
    }

    printf("[capture] stopped\n");
}

int audio_capture_save_start(audio_capture_t *rec, const char *path)
{
    if (!rec || !path)
        return -1;

    if (rec->save_fp)
        fclose(rec->save_fp);
    rec->save_data_bytes = 0;

    rec->save_fp = fopen(path, "wb");
    if (!rec->save_fp) {
        fprintf(stderr, "[capture] cannot open save file: %s\n", path);
        return -1;
    }

    fwrite("RIFF", 1, 4, rec->save_fp);
    {
        uint32_t riff_size = 0;
        fwrite(&riff_size, 4, 1, rec->save_fp);
    }
    fwrite("WAVE", 1, 4, rec->save_fp);

    fwrite("fmt ", 1, 4, rec->save_fp);
    {
        uint32_t fmt_size = 16;
        fwrite(&fmt_size, 4, 1, rec->save_fp);
    }
    {
        uint16_t audio_format = 1;
        fwrite(&audio_format, 2, 1, rec->save_fp);
    }
    {
        uint16_t num_channels = (uint16_t)rec->channel;
        fwrite(&num_channels, 2, 1, rec->save_fp);
    }
    {
        uint32_t sample_rate = (uint32_t)rec->sample_rate;
        fwrite(&sample_rate, 4, 1, rec->save_fp);
    }
    {
        uint32_t byte_rate = (uint32_t)(rec->sample_rate * rec->channel
                                        * rec->bit_width / 8);
        fwrite(&byte_rate, 4, 1, rec->save_fp);
    }
    {
        uint16_t block_align = (uint16_t)(rec->channel * rec->bit_width / 8);
        fwrite(&block_align, 2, 1, rec->save_fp);
    }
    {
        uint16_t bits_per_sample = (uint16_t)rec->bit_width;
        fwrite(&bits_per_sample, 2, 1, rec->save_fp);
    }

    fwrite("data", 1, 4, rec->save_fp);
    {
        uint32_t data_size = 0;
        fwrite(&data_size, 4, 1, rec->save_fp);
    }

    printf("[capture] saving audio to: %s\n", path);
    return 0;
}
