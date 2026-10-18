/**
 * cry_detect.h — 哭声识别统一接口
 *
 * 封装 Mel 预处理 + 推理引擎 + 报警策略, 内部模型消费线程处理音频。
 * 与录音模块 (audio_capture.h) 相互独立: 调用者自行决定音频来源
 * (录音回调 / wav 文件 / 网络流), 通过 cry_detect_feed 送入, 数据任意大小。
 *
 * 推理引擎由 cry_detect 内部按名创建 (平台适配), 调用者只传引擎名
 * 和模型路径字符串; 引擎生命周期由 cry_detect 接管。
 *
 * 用法 (实时录音模式):
 *   cry_detect_t *d = cry_detect_create(NULL, NULL, NULL, NULL);  // 平台默认引擎
 *   cry_detect_set_listener(d, on_frame, on_onset, on_offset, NULL);
 *   cry_detect_start(d);                       // 启动内部模型消费线程
 *   audio_capture_start(rec, capture_cb, d);   // 录音回调里调 cry_detect_feed
 *   ...
 *   cry_detect_stop(d);                        // 排空缓冲, 停止线程
 *   cry_detect_destroy(d);
 *
 * 用法 (wav 文件模式):
 *   cry_detect_t *d = cry_detect_create("pure_c", "model.bin", NULL, NULL);
 *   cry_detect_set_listener(d, on_frame, on_onset, on_offset, NULL);
 *   cry_detect_start(d);
 *   循环读文件: cry_detect_feed(d, pcm, n);    // 任意数据大小
 *   cry_detect_stop(d);
 *   cry_detect_destroy(d);
 */

#ifndef CRY_DETECT_H
#define CRY_DETECT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 识别事件 (报警策略输出, 用于事件结束回调) */
typedef struct {
    float start_time;       /* 事件开始时间 (秒) */
    float end_time;         /* 事件结束时间 (秒) */
    float confidence;       /* 事件置信度 */
    float max_confidence;   /* 事件内最大帧置信度 */
    int   frame_count;      /* 事件持续帧数 */
} cry_detect_event_t;

/* 帧级回调: 每帧识别结果 (模型线程内执行) */
typedef void (*cry_detect_frame_cb_t)(float cry_prob, float timestamp,
                                      void *user_data);

/* 事件开始回调: 策略判定哭声开始, 只有开始时间 */
typedef void (*cry_detect_onset_cb_t)(float start_time, void *user_data);

/* 事件结束回调: 策略判定哭声结束 (或停止识别时未结束的事件), 完整事件信息 */
typedef void (*cry_detect_offset_cb_t)(const cry_detect_event_t *event,
                                       void *user_data);

typedef struct cry_detect_s cry_detect_t;

/* 创建/销毁; 推理引擎由内部按 engine_type 工厂创建 (model_path 为其权重
 * 文件), 引擎不可用或创建失败返回 NULL; engine_type NULL=平台默认引擎,
 * model_path NULL=引擎默认路径; alarm_name/alarm_params 可传 NULL (默认策略) */
cry_detect_t *cry_detect_create(const char *engine_type,  /* 引擎名, NULL=平台默认 */
                                const char *model_path,   /* 模型文件路径, NULL=引擎默认 */
                                const char *alarm_name,   /* 报警策略名, NULL=默认 */
                                const char *alarm_params);/* 策略参数 key=val,key=val, NULL=默认 */
void cry_detect_destroy(cry_detect_t *det);

/* 设置事件回调 (create 后调用, 也可在运行中调整); 不需要的回调传 NULL */
void cry_detect_set_listener(cry_detect_t *det,
                             cry_detect_frame_cb_t  on_frame,
                             cry_detect_onset_cb_t  on_onset,
                             cry_detect_offset_cb_t on_offset,
                             void *user_data);

/* 启动/停止识别: 启动内部模型消费线程 / 排空缓冲后停止线程 */
int  cry_detect_start(cry_detect_t *det);
void cry_detect_stop(cry_detect_t *det);
int  cry_detect_is_running(cry_detect_t *det);

/* 设置事件识别策略 (停止状态下调用) */
int cry_detect_set_alarm(cry_detect_t *det, const char *alarm_name,
                         const char *alarm_params);

/* 送入 PCM 数据 (16bit 单声道 16kHz), 线程安全, 任意数据大小 */
int cry_detect_feed(cry_detect_t *det, const int16_t *pcm, int num_samples);

#ifdef __cplusplus
}
#endif

#endif /* CRY_DETECT_H */
