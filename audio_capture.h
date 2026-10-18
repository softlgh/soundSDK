/**
 * audio_capture.h — 独立音频录音模块 (IMP 平台实现)
 *
 * 与哭声识别无关的完整录音封装, 可复用于任何需要录音的程序。
 * 启动后采集线程将 PCM 数据通过回调送出 (回调粒度 = 设备底层帧大小,
 * 与上层处理无关), 回调内请同步消费数据 (会覆盖/释放)。
 *
 * 用法:
 *   audio_capture_t *rec;
 *   audio_capture_init(&rec, 16000, 1, 16, 0, 0);   // 后两个 0=平台默认
 *   audio_capture_start(rec, on_pcm, user_data);    // 启动采集线程
 *   ...
 *   audio_capture_stop(rec);
 *   audio_capture_release(rec);
 */

#ifndef AUDIO_CAPTURE_H
#define AUDIO_CAPTURE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* PCM 数据回调: 在采集线程中执行, 数据在回调返回后失效 */
typedef void (*audio_capture_cb_t)(const int16_t *pcm, int num_samples,
                                   void *user_data);

typedef struct audio_capture_s audio_capture_t;

/* 创建/销毁录音器; frame_num/num_per_frame 为设备底层缓冲参数, 0=平台默认 */
int  audio_capture_init(audio_capture_t **recorder,
                        int sample_rate,   /* 采样率 Hz, 如 16000 */
                        int channel,       /* 声道数, 如 1 */
                        int bit_width,     /* 位宽 bit, 如 16 */
                        int frame_num,     /* 设备缓冲帧数, 0=平台默认 */
                        int num_per_frame);/* 每帧采样数 (回调粒度), 0=平台默认 */
void audio_capture_release(audio_capture_t *rec);

/* 启动/停止录音 (启动后数据经回调送出) */
int  audio_capture_start(audio_capture_t *rec, audio_capture_cb_t cb,
                         void *user_data);
void audio_capture_stop(audio_capture_t *rec);

/* 录音同时保存到 WAV 文件 (可随时调用, 停止时补全文件头) */
int audio_capture_save_start(audio_capture_t *rec, const char *path);

#ifdef __cplusplus
}
#endif

#endif /* AUDIO_CAPTURE_H */
