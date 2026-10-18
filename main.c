/**
 * main.c — 哭声检测 wav 文件模式入口 (跨平台)
 *
 * 只依赖对外接口 cry_detect.h: 引擎由 -e/-w 指定 (cry_detect_create
 * 内部按名创建), 音频来自 wav 文件, 经 cry_detect_feed 送入识别器。
 *
 * 用法:
 *   ./cry_detect -e pure_c -w model_weights_v2.bin -f test_cry.wav
 *   ./cry_detect -e magik -w cry_detect_v7.mgk -f test.wav -s 5.0 -d 3.0
 *   ./cry_detect -e svp_acl -w cry_detect_int8.om -f test.wav -a dual_confirm_envelope
 *
 * 输出末尾汇总行 (供 test_batch.sh 解析):
 *   [Summary] avg cry: X notcry: Y (N frames)
 *   [Summary] total: Nms
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "cry_detect.h"

#define FEED_CHUNK  16000

/* ── 全局统计 (模型线程写, 主线程在 stop 后读) ──────────────── */

static int    g_frame_count = 0;
static double g_cry_sum = 0.0;

static void on_frame(float cry_prob, float timestamp, void *user_data)
{
    (void)user_data;
    g_frame_count++;
    g_cry_sum += cry_prob;
    printf("%8.2fs  cry=%.4f\n", timestamp, cry_prob);
}

static void on_onset(float start_time, void *user_data)
{
    (void)user_data;
    printf("[ALARM] CRY START  at %.2fs\n", start_time);
}

static void on_offset(const cry_detect_event_t *ev, void *user_data)
{
    (void)user_data;
    printf("[ALARM] CRY END    at %.2fs (dur=%.2fs, conf=%.3f, max=%.3f, frames=%d)\n",
           ev->end_time, ev->end_time - ev->start_time,
           ev->confidence, ev->max_confidence, ev->frame_count);
}

/* ── 墙钟时间 (ms) ───────────────────────────────────────────── */

#if defined(_WIN32)
  #include <windows.h>
  static double now_ms(void) { return (double)GetTickCount64(); }
#else
  #include <sys/time.h>
  static double now_ms(void)
  {
      struct timeval tv;
      gettimeofday(&tv, NULL);
      return (double)tv.tv_sec * 1000.0 + (double)tv.tv_usec / 1000.0;
  }
#endif

/* ── WAV 读取 ────────────────────────────────────────────────── */

static int read_wav_pcm(const char *path, int16_t **pcm_out,
                        int *num_samples_out, int *sample_rate_out)
{
    FILE *fp;
    char  chunk_id[4];
    uint32_t chunk_size;
    uint16_t audio_format, channels, bits_per_sample;
    int sample_rate = 0;
    int16_t *pcm_data = NULL;
    int num_samples = 0;
    int found_data = 0;

    fp = fopen(path, "rb");
    if (!fp) {
        fprintf(stderr, "[ERROR] Cannot open: %s\n", path);
        return -1;
    }

    if (fread(chunk_id, 1, 4, fp) != 4 || memcmp(chunk_id, "RIFF", 4) != 0) {
        fprintf(stderr, "[ERROR] Not a RIFF file: %s\n", path);
        fclose(fp);
        return -1;
    }
    fseek(fp, 4, SEEK_CUR);   /* RIFF size */
    if (fread(chunk_id, 1, 4, fp) != 4 || memcmp(chunk_id, "WAVE", 4) != 0) {
        fprintf(stderr, "[ERROR] Not a WAVE file: %s\n", path);
        fclose(fp);
        return -1;
    }

    while (fread(chunk_id, 1, 4, fp) == 4) {
        if (fread(&chunk_size, 4, 1, fp) != 1) break;

        if (memcmp(chunk_id, "fmt ", 4) == 0) {
            if (chunk_size < 16) { fclose(fp); return -1; }
            if (fread(&audio_format, 2, 1, fp) != 1) break;
            if (fread(&channels, 2, 1, fp) != 1) break;
            if (fread(&sample_rate, 4, 1, fp) != 1) break;
            fseek(fp, 6, SEEK_CUR);   /* byte_rate + block_align */
            if (fread(&bits_per_sample, 2, 1, fp) != 1) break;
            fseek(fp, chunk_size - 16, SEEK_CUR);

            if (audio_format != 1) {
                fprintf(stderr, "[ERROR] Only PCM format supported (got %u)\n",
                        audio_format);
                fclose(fp);
                return -1;
            }
            if (channels != 1) {
                fprintf(stderr, "[ERROR] Only mono supported (got %u channels)\n",
                        channels);
                fclose(fp);
                return -1;
            }
            if (bits_per_sample != 16) {
                fprintf(stderr, "[ERROR] Only 16-bit supported (got %u bit)\n",
                        bits_per_sample);
                fclose(fp);
                return -1;
            }
        } else if (memcmp(chunk_id, "data", 4) == 0) {
            found_data = 1;
            pcm_data = (int16_t *)malloc(chunk_size);
            if (!pcm_data) { fclose(fp); return -1; }
            num_samples = (int)fread(pcm_data, 2, chunk_size / 2, fp);
            break;
        } else {
            fseek(fp, chunk_size, SEEK_CUR);
        }
    }

    fclose(fp);

    if (!found_data || !pcm_data || num_samples == 0) {
        free(pcm_data);
        fprintf(stderr, "[ERROR] No PCM data found in WAV: %s\n", path);
        return -1;
    }

    *pcm_out = pcm_data;
    *num_samples_out = num_samples;
    *sample_rate_out = sample_rate;

    printf("[WAV] %s: %d samples, %d Hz, mono, 16-bit\n",
           path, num_samples, sample_rate);
    return 0;
}

/* ── 命令行帮助 ──────────────────────────────────────────────── */

static void print_usage(const char *prog)
{
    fprintf(stderr, "Usage: %s -f <file.wav> [options]\n", prog);
    fprintf(stderr, "  -e <engine>     推理引擎 (pure_c/int8/svp_acl/magik, default: 平台默认)\n");
    fprintf(stderr, "  -w <path>       模型权重文件路径 (default: 引擎默认)\n");
    fprintf(stderr, "  -f <file.wav>   WAV 文件 (16kHz, 16bit, mono, 必填)\n");
    fprintf(stderr, "  -s <sec>        跳过开头 sec 秒 (default: 0)\n");
    fprintf(stderr, "  -d <sec>        只处理 sec 秒 (default: 到文件尾)\n");
    fprintf(stderr, "  -a <name>       报警策略名 (default: asymmetric_envelope)\n");
    fprintf(stderr, "  -p <params>     报警策略参数, 格式 key=val,key=val\n");
    fprintf(stderr, "  -h              显示帮助\n");
}

/* ── 主函数 ──────────────────────────────────────────────────── */

int main(int argc, char **argv)
{
    const char *engine_type = NULL;   /* NULL = 平台默认引擎 */
    const char *weight_path = NULL;
    const char *wav_path = NULL;
    const char *alarm_name = NULL;
    const char *alarm_params = NULL;
    double start_sec = 0.0, dur_sec = 0.0;
    cry_detect_t *det;
    int16_t *pcm = NULL;
    int num_samples = 0, sample_rate = 0;
    int skip, total, pos;
    double t0, t1;
    int i;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-e") == 0 && i + 1 < argc) {
            engine_type = argv[++i];
        } else if (strcmp(argv[i], "-w") == 0 && i + 1 < argc) {
            weight_path = argv[++i];
        } else if (strcmp(argv[i], "-f") == 0 && i + 1 < argc) {
            wav_path = argv[++i];
        } else if (strcmp(argv[i], "-s") == 0 && i + 1 < argc) {
            start_sec = atof(argv[++i]);
        } else if (strcmp(argv[i], "-d") == 0 && i + 1 < argc) {
            dur_sec = atof(argv[++i]);
        } else if (strcmp(argv[i], "-a") == 0 && i + 1 < argc) {
            alarm_name = argv[++i];
        } else if (strcmp(argv[i], "-p") == 0 && i + 1 < argc) {
            alarm_params = argv[++i];
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            print_usage(argv[0]);
            return 0;
        } else {
            fprintf(stderr, "[ERROR] Unknown option: %s\n", argv[i]);
            print_usage(argv[0]);
            return 1;
        }
    }

    if (!wav_path) {
        fprintf(stderr, "[ERROR] -f <file.wav> is required\n");
        print_usage(argv[0]);
        return 1;
    }

    if (engine_type) printf("Engine:  %s\n", engine_type);
    if (weight_path) printf("Weights: %s\n", weight_path);
    printf("WAV:     %s\n", wav_path);

    if (read_wav_pcm(wav_path, &pcm, &num_samples, &sample_rate) != 0)
        return 1;

    if (sample_rate != 16000) {
        fprintf(stderr, "[ERROR] WAV sample rate %d Hz, model expects 16000 Hz\n",
                sample_rate);
        free(pcm);
        return 1;
    }

    skip = (int)(start_sec * sample_rate);
    if (skip >= num_samples) {
        fprintf(stderr, "[ERROR] -s %.2f beyond file length (%.2fs)\n",
                start_sec, (double)num_samples / sample_rate);
        free(pcm);
        return 1;
    }
    total = (dur_sec > 0.0) ? (int)(dur_sec * sample_rate) : num_samples - skip;
    if (skip + total > num_samples) total = num_samples - skip;

    det = cry_detect_create(engine_type, weight_path, alarm_name, alarm_params);
    if (!det) {
        fprintf(stderr, "[ERROR] cry_detect_create failed\n");
        free(pcm);
        return 1;
    }
    cry_detect_set_listener(det, on_frame, on_onset, on_offset, NULL);

    cry_detect_start(det);

    t0 = now_ms();
    for (pos = 0; pos < total; pos += FEED_CHUNK) {
        int n = total - pos;
        if (n > FEED_CHUNK) n = FEED_CHUNK;
        cry_detect_feed(det, pcm + skip + pos, n);
    }

    cry_detect_stop(det);   /* 排空缓冲 (内部补零保证短片段至少出 1 帧), 等待模型线程处理完 */
    t1 = now_ms();

    free(pcm);

    if (g_frame_count > 0) {
        double avg_cry = g_cry_sum / g_frame_count;
        printf("\n[Summary] avg cry: %.4f notcry: %.4f (%d frames)\n",
               avg_cry, 1.0 - avg_cry, g_frame_count);
    } else {
        printf("\n[Summary] no frames processed\n");
    }
    printf("[Summary] total: %dms\n", (int)(t1 - t0));

    cry_detect_destroy(det);
    return 0;
}
