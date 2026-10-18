/**
 * cry_detect.c — 哭声识别统一接口实现
 *
 * 内部流程: 调用者 feed(任意大小) → 内部 10 秒环形缓冲拼 1 秒块
 *         → 模型线程维护 5 秒滑窗 → Mel 频谱图 → 推理
 *         → 报警策略 → 事件回调 (模型线程内执行)
 */

#include "cry_detect.h"
#include "crydetect_engine_api.h"   /* 闭源推理库公开接口 (mel 声明 + inference_engine.h) */
#include "alarm_strategy.h"
#include "audio_buffer.h"
#include "tinycthread.h"
#include "config.h"             /* 内部: DEFAULT_ENGINE */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>

/* 引擎输出上限 (当前所有引擎输出 2 或 8 维, 上限取 64 足够) */
#define CRY_MAX_OUTPUTS  64

struct cry_detect_s {
    char alarm_name[64];
    char alarm_params[128];

    cry_detect_frame_cb_t  on_frame;
    cry_detect_onset_cb_t  on_onset;
    cry_detect_offset_cb_t on_offset;
    void *user_data;

    mel_spec_ctx_t mel;
    inference_engine_t *engine;
    alarm_strategy_t *alarm;

    float *mel_buf;
    float *out_buf;

    /* 内部缓冲 (生产者 feed 写入) */
    audio_buf_t buf;                          /* 10 槽环形缓冲 (10 秒) */
    int16_t pending[AUDIO_SLOT_SAMPLES];      /* 残渣缓冲 (< 1 秒) */
    int pending_len;

    /* 绝对槽号分配 (原始数据流时间轴, 丢弃的槽也占位) */
    int64_t slots_written;                    /* 已分配的绝对槽号, 0-based */
    int64_t slot_abs[AUDIO_BUF_SLOTS];        /* 各物理槽位对应的绝对槽号 */

    /* 模型消费线程 */
    thrd_t thread;
    volatile int running;
    volatile int started;

    /* 模型线程 5 秒滑窗 */
    int16_t win_buf[MEL_IN_SAMPLES];
    int win_filled_slots;
    int64_t last_slot_abs;                    /* 刚消费槽的绝对槽号 */

    mtx_t lock;
};

/* ── 生产者: 任意大小数据 → 1 秒槽 ─────────────────────────────── */

static void write_slot(cry_detect_t *d, const int16_t *slot_data)
{
    int slot = audio_buf_get_write_slot(&d->buf);
    if (slot < 0) {
        fprintf(stderr, "[cry_detect] WARNING: buffer full, dropping 1s audio\n");
        d->slots_written++;   /* 丢弃的槽也占用数据流位置 */
        return;
    }
    d->slot_abs[slot] = d->slots_written++;
    if (slot_data)   /* NULL 表示写静音槽 (stop 时补零出最后一帧) */
        memcpy(d->buf.slots[slot].data, slot_data, AUDIO_SLOT_BYTES);
    else
        memset(d->buf.slots[slot].data, 0, AUDIO_SLOT_BYTES);
    audio_buf_commit(&d->buf, slot, 0);
}

int cry_detect_feed(cry_detect_t *d, const int16_t *pcm, int num_samples)
{
    int pos = 0;

    if (!d || !pcm || num_samples <= 0)
        return -1;

    mtx_lock(&d->lock);

    /* 先补残渣为一整槽 */
    if (d->pending_len > 0) {
        int fill = AUDIO_SLOT_SAMPLES - d->pending_len;
        if (fill > num_samples) fill = num_samples;
        memcpy(d->pending + d->pending_len, pcm, (size_t)fill * sizeof(int16_t));
        d->pending_len += fill;
        pos = fill;
        if (d->pending_len == AUDIO_SLOT_SAMPLES) {
            write_slot(d, d->pending);
            d->pending_len = 0;
        }
    }

    /* 整槽写入 */
    while (num_samples - pos >= AUDIO_SLOT_SAMPLES) {
        write_slot(d, pcm + pos);
        pos += AUDIO_SLOT_SAMPLES;
    }

    /* 剩余不足一槽的存残渣 */
    if (pos < num_samples) {
        memcpy(d->pending, pcm + pos,
               (size_t)(num_samples - pos) * sizeof(int16_t));
        d->pending_len = num_samples - pos;
    }

    mtx_unlock(&d->lock);
    return 0;
}

/* ── 消费者: 模型线程 ──────────────────────────────────────────── */

static void process_window(cry_detect_t *d)
{
    alarm_event_t ev;
    cry_detect_event_t cev;
    float timestamp;
    struct timespec t0, t1, t2;

    clock_gettime(CLOCK_MONOTONIC, &t0);
    if (mel_spec_compute(&d->mel, d->win_buf, d->mel_buf) < 0)
        return;
    clock_gettime(CLOCK_MONOTONIC, &t1);

    if (d->engine->run(d->engine, d->mel_buf, d->out_buf) != 0)
        return;
    clock_gettime(CLOCK_MONOTONIC, &t2);

    /* 性能日志: 每 50 帧 (~1 分钟) 打印一次, 便于观察实时余量 */
    {
        static int perf_cnt = 0;
        if (++perf_cnt >= 50) {
            double mel_ms = (t1.tv_sec - t0.tv_sec) * 1e3 + (t1.tv_nsec - t0.tv_nsec) * 1e-6;
            double run_ms = (t2.tv_sec - t1.tv_sec) * 1e3 + (t2.tv_nsec - t1.tv_nsec) * 1e-6;
            perf_cnt = 0;
            fprintf(stderr, "[perf] mel=%.0fms infer=%.0fms score=%.3f\n",
                    mel_ms, run_ms, d->out_buf[1]);
        }
    }

    /* 窗口起始的绝对槽号 (数据流时间, 丢弃段也占位) */
    timestamp = (float)(d->last_slot_abs - (MEL_FRAME_SEC - 1))
                * AUDIO_SLOT_SAMPLES / MEL_SR;

    if (d->on_frame)
        d->on_frame(d->out_buf[1], timestamp, d->user_data);

    if (d->alarm && d->alarm->update(d->alarm, d->out_buf[1], timestamp, &ev)) {
        if (ev.is_onset) {
            if (d->on_onset)
                d->on_onset(ev.start_time, d->user_data);
        } else {
            if (d->on_offset) {
                cev.start_time = ev.start_time;
                cev.end_time = ev.end_time;
                cev.confidence = ev.confidence;
                cev.max_confidence = ev.max_confidence;
                cev.frame_count = ev.frame_count;
                d->on_offset(&cev, d->user_data);
            }
        }
    }
}

static int model_thread(void *arg)
{
    cry_detect_t *d = (cry_detect_t *)arg;

    while (d->running || audio_buf_readable_count(&d->buf) > 0) {
        int16_t slot_pcm[AUDIO_SLOT_SAMPLES];
        int idx = audio_buf_wait_readable(&d->buf, 1, 1000);

        if (idx < 0)
            continue;

        audio_buf_copy_slots(&d->buf, idx, 1, slot_pcm);
        d->last_slot_abs = d->slot_abs[idx % AUDIO_BUF_SLOTS];
        audio_buf_advance_read(&d->buf, 1);

        /* 维护 5 秒滑窗 */
        memmove(d->win_buf, d->win_buf + AUDIO_SLOT_SAMPLES,
                (size_t)(MEL_FRAME_SEC - 1) * AUDIO_SLOT_BYTES);
        memcpy(d->win_buf + (MEL_FRAME_SEC - 1) * AUDIO_SLOT_SAMPLES,
               slot_pcm, AUDIO_SLOT_BYTES);

        if (++d->win_filled_slots >= MEL_FRAME_SEC)
            process_window(d);
    }
    return 0;
}

/* ── 生命周期 ──────────────────────────────────────────────────── */

cry_detect_t *cry_detect_create(const char *engine_type,
                                const char *model_path,
                                const char *alarm_name,
                                const char *alarm_params)
{
    cry_detect_t *d;
    const char *type = engine_type ? engine_type : DEFAULT_ENGINE;

    /* 引擎工厂 (内部平台适配接口): 不可用或创建失败返回 NULL */
    if (!inference_engine_available(type)) {
        fprintf(stderr, "[ERROR] engine '%s' not available in this build\n",
                type);
        return NULL;
    }

    d = (cry_detect_t *)calloc(1, sizeof(*d));
    if (!d)
        return NULL;

    strncpy(d->alarm_name,
            alarm_name ? alarm_name : ALARM_STRATEGY_ASYMMETRIC_ENVELOPE,
            sizeof(d->alarm_name) - 1);
    if (alarm_params)
        strncpy(d->alarm_params, alarm_params, sizeof(d->alarm_params) - 1);

    d->mel_buf = (float *)malloc(sizeof(float) * MEL_IMG_ROWS * MEL_IMG_COLS);
    if (!d->mel_buf)
        goto fail;

    if (mel_spec_init(&d->mel) != 0)
        goto fail;
    mel_spec_stream_reset(&d->mel);

    d->engine = inference_engine_create_with_path(type, model_path);
    if (!d->engine) {
        fprintf(stderr, "[ERROR] engine '%s' create failed\n", type);
        goto fail_mel;
    }
    if (d->engine->init(d->engine) != 0)
        goto fail_eng;

    if (d->engine->output_size < 2 ||
        d->engine->output_size > CRY_MAX_OUTPUTS) {
        fprintf(stderr, "[cry_detect] ERROR: engine output_size=%d invalid "
                        "(expected 2..%d, output[1] must be cry prob)\n",
                d->engine->output_size, CRY_MAX_OUTPUTS);
        goto fail_eng;
    }
    d->out_buf = (float *)malloc(sizeof(float) * d->engine->output_size);
    if (!d->out_buf)
        goto fail_eng;

    d->alarm = alarm_strategy_create(d->alarm_name, d->alarm_params);
    if (!d->alarm) {
        fprintf(stderr, "[cry_detect] ERROR: alarm strategy '%s' not found\n",
                d->alarm_name);
        goto fail_out;
    }

    audio_buf_init(&d->buf);
    mtx_init(&d->lock, mtx_plain);

    return d;

fail_out:
    free(d->out_buf);
fail_eng:
    d->engine->destroy(d->engine);
fail_mel:
    mel_spec_deinit(&d->mel);
fail:
    free(d->mel_buf);
    free(d);
    return NULL;
}

void cry_detect_set_listener(cry_detect_t *d,
                             cry_detect_frame_cb_t on_frame,
                             cry_detect_onset_cb_t on_onset,
                             cry_detect_offset_cb_t on_offset,
                             void *user_data)
{
    if (!d)
        return;

    mtx_lock(&d->lock);
    d->on_frame = on_frame;
    d->on_onset = on_onset;
    d->on_offset = on_offset;
    d->user_data = user_data;
    mtx_unlock(&d->lock);
}

void cry_detect_destroy(cry_detect_t *d)
{
    if (!d)
        return;

    if (d->started)
        cry_detect_stop(d);

    if (d->alarm)
        d->alarm->destroy(d->alarm);
    if (d->engine)
        d->engine->destroy(d->engine);
    mel_spec_deinit(&d->mel);
    mtx_destroy(&d->lock);

    free(d->out_buf);
    free(d->mel_buf);
    free(d);
}

int cry_detect_start(cry_detect_t *d)
{
    if (!d || d->started)
        return -1;

    /* 重置内部状态, 保证 stop→start 可重入 */
    d->win_filled_slots = 0;
    d->slots_written = 0;
    d->last_slot_abs = 0;
    memset(d->win_buf, 0, sizeof(d->win_buf));
    mel_spec_stream_reset(&d->mel);
    audio_buf_reset(&d->buf);

    d->running = 1;
    d->started = 1;

    if (thrd_create(&d->thread, model_thread, d) != thrd_success) {
        d->running = 0;
        d->started = 0;
        return -1;
    }
    return 0;
}

void cry_detect_stop(cry_detect_t *d)
{
    alarm_event_t ev;
    cry_detect_event_t cev;
    int has_final;

    if (!d || !d->started)
        return;

    /* 片段不足 5 秒滑窗时补零, 保证至少出 1 帧 (wav 文件短片段);
     * 已写槽数 = d->slots_written, 实时模式槽数足够时此循环不执行 */
    while (d->slots_written < MEL_FRAME_SEC)
        write_slot(d, NULL);

    d->running = 0;
    thrd_join(d->thread, NULL);   /* 线程消费完缓冲中剩余数据后退出 */
    d->started = 0;

    /* 停止识别时未结束的哭声事件在此上报 */
    has_final = d->alarm && d->alarm->flush(d->alarm, &ev);
    if (has_final && d->on_offset) {
        cev.start_time = ev.start_time;
        cev.end_time = ev.end_time;
        cev.confidence = ev.confidence;
        cev.max_confidence = ev.max_confidence;
        cev.frame_count = ev.frame_count;
        d->on_offset(&cev, d->user_data);
    }
}

int cry_detect_is_running(cry_detect_t *d)
{
    return d ? d->started : 0;
}

int cry_detect_set_alarm(cry_detect_t *d, const char *alarm_name,
                         const char *alarm_params)
{
    alarm_strategy_t *new_alarm;

    if (!d || !alarm_name)
        return -1;
    if (d->started) {
        fprintf(stderr, "[cry_detect] ERROR: set_alarm not allowed while running\n");
        return -1;
    }

    new_alarm = alarm_strategy_create(alarm_name, alarm_params);
    if (!new_alarm)
        return -1;

    mtx_lock(&d->lock);
    if (d->alarm)
        d->alarm->destroy(d->alarm);
    d->alarm = new_alarm;
    strncpy(d->alarm_name, alarm_name, sizeof(d->alarm_name) - 1);
    if (alarm_params)
        strncpy(d->alarm_params, alarm_params, sizeof(d->alarm_params) - 1);
    else
        d->alarm_params[0] = '\0';
    mtx_unlock(&d->lock);
    return 0;
}
