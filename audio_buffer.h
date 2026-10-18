/**
 * audio_buffer.h — 环形音频缓冲区 (线程安全, 跨平台)
 *
 * 设计:
 *   - 固定大小的环形缓冲, 10 个 slot, 每 slot = 1 秒 PCM (16000 samples int16)
 *   - 生产者 (录音线程): 获取空闲 slot → 写入 PCM → commit
 *   - 消费者 (处理线程): 等待 ≥5 个就绪 slot → 读取 → advance
 *
 * 线程安全 (基于 tinycthread):
 *   - mtx_t 保护所有共享状态
 *   - cnd_t 用于消费者等待
 *   - 生产者永不阻塞 (trylock), 录音不丢帧
 *
 * 跨平台:
 *   - 使用 tinycthread (Win32 原生线程 / POSIX pthread)
 *   - 无需 <pthread.h>, 无需 <windows.h>
 *
 * 内存:
 *   - 10 × 16000 × 2 bytes = 320 KB (int16 PCM)
 *   - 加上元数据: ~330 KB 总计
 *
 * 用法:
 *   audio_buf_t buf;
 *   audio_buf_init(&buf);
 *
 *   // 生产者 (录音线程):
 *   int slot = audio_buf_get_write_slot(&buf);
 *   if (slot >= 0) {
 *       memcpy(buf.slots[slot].data, pcm, 32000);
 *       audio_buf_commit(&buf, slot, timestamp_ms);
 *   }
 *
 *   // 消费者 (处理线程):
 *   int idx = audio_buf_wait_readable(&buf, 5, 2000);
 *   if (idx >= 0) {
 *       audio_buf_copy_slots(&buf, idx, 5, dst_pcm);
 *       audio_buf_advance_read(&buf, 1);  // 每次前进 1 秒
 *   }
 */

#ifndef AUDIO_BUFFER_H
#define AUDIO_BUFFER_H

#include <stdint.h>
#include "tinycthread.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ── 常量 ──────────────────────────────────────────────────── */

#define AUDIO_BUF_SLOTS       10    /* 环形缓冲 slot 数 (~10 秒) */
/* 15975 = 45 * 355 (MEL_HOP_LENGTH), 保证 mel 子帧在窗口间完美对齐,
 * 使流式子帧缓存可用 (80% FFT 复用). 约 0.998 秒, 与 1 秒误差 0.16%. */
#define AUDIO_SLOT_SAMPLES    15975
#define AUDIO_SLOT_BYTES      (AUDIO_SLOT_SAMPLES * sizeof(int16_t))

/* ── 数据结构 ──────────────────────────────────────────────── */

typedef struct {
    int16_t data[AUDIO_SLOT_SAMPLES];  /* PCM 数据 */
    int     ready;                      /* 0=空闲/已消费, 1=就绪待处理 */
    uint64_t timestamp_ms;              /* 此 chunk 起始时间戳 (ms) */
} audio_slot_t;

typedef struct {
    audio_slot_t slots[AUDIO_BUF_SLOTS];

    /* 读写指针 (只增不减, 模 SLOTS) */
    volatile int write_idx;  /* 下一个可写的 slot 索引 */
    volatile int read_idx;   /* 下一个待读的 slot 索引 */

    /* 线程同步 (tinycthread) */
    mtx_t mutex;
    cnd_t cond;

    /* 统计 */
    volatile int overrun_count;   /* 生产者覆盖未消费 slot 的次数 */
    volatile int underrun_count;  /* 消费者等待超时的次数 */
} audio_buf_t;

/* ── API ───────────────────────────────────────────────────── */

/**
 * 初始化环形缓冲区
 * 必须在使用前调用一次 (单线程初始化, 无需锁)
 */
void audio_buf_init(audio_buf_t *buf);

/**
 * 获取可写入的 slot 索引 (生产者)
 *
 * 如果 write_idx 追上 read_idx (缓冲区满), 返回 -1 表示丢弃当前帧.
 * 生产者不阻塞等待.
 *
 * @return slot 索引 [0, SLOTS-1], 或 -1 表示满
 */
int audio_buf_get_write_slot(audio_buf_t *buf);

/**
 * 提交已写入的 slot (生产者)
 *
 * @param slot_idx    由 get_write_slot 返回的索引
 * @param timestamp_ms 此 slot 起始的毫秒时间戳
 */
void audio_buf_commit(audio_buf_t *buf, int slot_idx, uint64_t timestamp_ms);

/**
 * 等待可读 slot 达到指定数量 (消费者, 阻塞)
 *
 * @param min_count  最少需要的就绪 slot 数 (通常 = 5)
 * @param timeout_ms 超时 (ms), 0=无限等待, <0=立即返回
 * @return 第一个可读 slot 的索引 (read_idx), 或 -1 超时
 */
int audio_buf_wait_readable(audio_buf_t *buf, int min_count, int timeout_ms);

/**
 * 拷贝连续的 slot 数据到目标缓冲 (消费者)
 *
 * @param start_idx  起始 slot 索引 (read_idx)
 * @param count      要拷贝的 slot 数
 * @param dst        目标缓冲区 [count * AUDIO_SLOT_SAMPLES]
 */
void audio_buf_copy_slots(audio_buf_t *buf, int start_idx, int count,
                          int16_t *dst);

/**
 * 前进读指针 (消费者, 消费完后调用)
 *
 * @param count  要消费的 slot 数 (通常 = 1, 实现 1 秒步长)
 */
void audio_buf_advance_read(audio_buf_t *buf, int count);

/**
 * 获取当前可读的就绪 slot 数量 (非阻塞)
 */
int audio_buf_readable_count(audio_buf_t *buf);

/**
 * 获取当前空闲的 slot 数量 (非阻塞)
 */
int audio_buf_writable_count(audio_buf_t *buf);

/**
 * 重置缓冲区 (丢弃所有未处理数据)
 */
void audio_buf_reset(audio_buf_t *buf);

#ifdef __cplusplus
}
#endif

#endif /* AUDIO_BUFFER_H */
