/**
 * main_mic.c — 哭声检测实时麦克风模式入口 (跨平台)
 *
 * 音频来自平台 audio_capture 实现 (t33 IMP / hisi3519 MPP),
 * 引擎由 -e/-w 指定, 默认引擎按编译宏选择 (config.h DEFAULT_ENGINE)。
 *
 * 用法:
 *   ./cry_detect -e magik -w cry_detect_v7.mgk
 *   ./cry_detect -e pure_c --save-wav /mnt/sda0/recording.wav
 *   ./cry_detect -e magik -w cry_detect_v7.mgk -a dual_confirm_envelope -p "min_gap=1.0"
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if !defined(IDF_VER)
#include <signal.h>
#endif
#include <unistd.h>

#include "cry_detect.h"
#include "audio_capture.h"

static volatile int g_running = 1;

#if !defined(IDF_VER)  /* ESP-IDF 的 newlib 没有 signal() 实现 */
static void handle_sigint(int sig)
{
    (void)sig;
    printf("\n[SIGNAL] Ctrl+C, stopping...\n");
    g_running = 0;
}
#endif

static int g_dot_count = 0;

/* 帧级回调: 无哭声打点, 概率>0.5 打印一行哭声帧 */
static void on_frame(float cry_prob, float timestamp, void *user_data)
{
    (void)user_data;
    if (cry_prob > 0.5f) {
        if (g_dot_count > 0) {            /* 结束当前点行 */
            printf("\n");
            g_dot_count = 0;
        }
        printf("pro=%.2f @ %.2fs\n", cry_prob, timestamp);
        fflush(stdout);
    } else {
        printf(".");
        fflush(stdout);
        if (++g_dot_count >= 80) {
            printf("\n");
            g_dot_count = 0;
        }
    }
}

static void on_onset(float start_time, void *user_data)
{
    (void)user_data;
    printf("\n>>> CRY START  at %.2fs\n", start_time);
}

static void on_offset(const cry_detect_event_t *ev, void *user_data)
{
    (void)user_data;
    printf("\n>>> CRY END    at %.2fs  (dur=%.2fs, conf=%.3f, max=%.3f, frames=%d)\n",
           ev->end_time, ev->end_time - ev->start_time,
           ev->confidence, ev->max_confidence, ev->frame_count);
}

/* 录音回调: 把采集到的 PCM 送入哭声识别器 */
static void capture_cb(const int16_t *pcm, int num_samples, void *user_data)
{
    cry_detect_t *det = (cry_detect_t *)user_data;
    cry_detect_feed(det, pcm, num_samples);
}

static void print_usage(const char *prog)
{
    fprintf(stderr, "Usage: %s [options]\n", prog);
    fprintf(stderr, "  -e <engine>     推理引擎 (pure_c/int8/svp_acl/magik/espdl, default: 平台默认)\n");
    fprintf(stderr, "  -w <path>       模型权重文件路径 (default: 引擎默认)\n");
    fprintf(stderr, "  -a <name>       报警策略名 (default: asymmetric_envelope)\n");
    fprintf(stderr, "  -p <params>     报警策略参数, 格式 key=val,key=val\n");
    fprintf(stderr, "  --save-wav FILE 保存录音到 WAV 文件\n");
    fprintf(stderr, "  -h              显示帮助\n");
}

int cry_detect_mic_main(int argc, char **argv)
{
    const char *engine_type = NULL;   /* NULL = 平台默认引擎 */
    const char *weight_path = NULL;
    const char *alarm_name = NULL;
    const char *alarm_params = NULL;
    const char *save_wav = NULL;
    audio_capture_t *recorder = NULL;
    cry_detect_t *det;
    int i;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-e") == 0 && i + 1 < argc) {
            engine_type = argv[++i];
        } else if (strcmp(argv[i], "-w") == 0 && i + 1 < argc) {
            weight_path = argv[++i];
        } else if (strcmp(argv[i], "-a") == 0 && i + 1 < argc) {
            alarm_name = argv[++i];
        } else if (strcmp(argv[i], "-p") == 0 && i + 1 < argc) {
            alarm_params = argv[++i];
        } else if (strcmp(argv[i], "--save-wav") == 0 && i + 1 < argc) {
            save_wav = argv[++i];
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            print_usage(argv[0]);
            return 0;
        } else {
            fprintf(stderr, "[ERROR] Unknown option: %s\n", argv[i]);
            print_usage(argv[0]);
            return 1;
        }
    }

    if (engine_type) printf("Engine:  %s\n", engine_type);
    if (weight_path) printf("Weights: %s\n", weight_path);
    if (save_wav) printf("Save:    %s\n", save_wav);

#if !defined(IDF_VER)  /* ESP-IDF 无 signal, 板子上靠重启停止 */
    signal(SIGINT, handle_sigint);
    signal(SIGTERM, handle_sigint);
#endif

    det = cry_detect_create(engine_type, weight_path, alarm_name, alarm_params);
    if (!det) {
        fprintf(stderr, "[ERROR] cry_detect_create failed\n");
        return 1;
    }
    cry_detect_set_listener(det, on_frame, on_onset, on_offset, NULL);

    cry_detect_start(det);

    if (audio_capture_init(&recorder, 16000, 1, 16, 0, 0) != 0) {
        fprintf(stderr, "[ERROR] audio_capture_init failed\n");
        cry_detect_stop(det);
        cry_detect_destroy(det);
        return 1;
    }

    if (save_wav) audio_capture_save_start(recorder, save_wav);

    printf("\n[Audio] Starting capture...\n");
    if (audio_capture_start(recorder, capture_cb, det) != 0) {
        fprintf(stderr, "[ERROR] audio_capture_start failed\n");
        audio_capture_release(recorder);
        cry_detect_stop(det);
        cry_detect_destroy(det);
        return 1;
    }

    printf("[Audio] Capture started, press Ctrl+C to stop\n");
    while (g_running) usleep(100000);

    printf("\n[Audio] Stopping capture...\n");
    audio_capture_stop(recorder);
    audio_capture_release(recorder);

    cry_detect_stop(det);
    cry_detect_destroy(det);

    printf("Done.\n");
    return 0;
}

/* 标准入口 (t33/hisi3519 等 Linux 平台; ESP-IDF 不支持标准 main,
 * esp32s3 平台的入口 app_main 直接调用 cry_detect_mic_main) */
int main(int argc, char **argv)
{
    return cry_detect_mic_main(argc, argv);
}
