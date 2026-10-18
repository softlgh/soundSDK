/**
 * audio_buffer.c — 环形音频缓冲区实现 (跨平台: tinycthread)
 */

#include "audio_buffer.h"
#include "config.h"
#include <string.h>

/* ── 平台时间头文件 ────────────────────────────────────────── */
/* 注意: 不在 Windows 使用 linux2Windows sys/time.h,
 * 因为 tinycthread.h 先用 WIN32_LEAN_AND_MEAN 包含了 windows.h,
 * 导致 struct timeval (定义在 winsock2.h) 不可用.
 * 改用 C11 timespec_get() 或 GetTickCount64(). */
#if defined(_TTHREAD_WIN32_)
  #include <windows.h>         /* GetTickCount64() */
#else
  #include <sys/time.h>        /* POSIX: gettimeofday() */
#endif

/* ── 辅助宏 ────────────────────────────────────────────────── */

#define SLOT_INDEX(idx)  ((idx) % AUDIO_BUF_SLOTS)

/* ── 初始化 ────────────────────────────────────────────────── */

void audio_buf_init(audio_buf_t *buf)
{
    memset(buf, 0, sizeof(*buf));
    mtx_init(&buf->mutex, mtx_plain);
    cnd_init(&buf->cond);
    buf->write_idx = 0;
    buf->read_idx = 0;
    buf->overrun_count = 0;
    buf->underrun_count = 0;
}

/* ── 生产者 API ────────────────────────────────────────────── */

int audio_buf_get_write_slot(audio_buf_t *buf)
{
    int slot, result = -1;

    mtx_lock(&buf->mutex);

    /* 检查是否有空闲 slot:
     *   可写数量 = SLOTS - (write_idx - read_idx) */
    int used = buf->write_idx - buf->read_idx;
    if (used < AUDIO_BUF_SLOTS) {
        slot = SLOT_INDEX(buf->write_idx);
        buf->slots[slot].ready = 0;  /* 标记为写入中 */
        buf->write_idx++;
        result = slot;
    } else {
        buf->overrun_count++;
    }

    mtx_unlock(&buf->mutex);
    return result;
}

void audio_buf_commit(audio_buf_t *buf, int slot_idx, uint64_t timestamp_ms)
{
    mtx_lock(&buf->mutex);

    buf->slots[slot_idx].timestamp_ms = timestamp_ms;
    buf->slots[slot_idx].ready = 1;

    /* 唤醒消费者 */
    cnd_signal(&buf->cond);

    mtx_unlock(&buf->mutex);
}

/* ── 消费者 API ────────────────────────────────────────────── */

int audio_buf_wait_readable(audio_buf_t *buf, int min_count, int timeout_ms)
{
    int result;

    mtx_lock(&buf->mutex);

    /* 检查条件: write_idx - read_idx >= min_count */
    while (buf->write_idx - buf->read_idx < min_count) {
        if (timeout_ms == 0) {
            /* 无限等待 */
            cnd_wait(&buf->cond, &buf->mutex);
        } else if (timeout_ms < 0) {
            /* 立即返回 */
            result = -1;
            goto done;
        } else {
            /* 定时等待: 构造绝对时间点 */
            struct timespec ts;
#if defined(_TTHREAD_WIN32_)
            /* Windows: 使用 GetTickCount64 (毫秒粒度) */
            {
                ULONGLONG now_ms = GetTickCount64();
                ULONGLONG target_ms = now_ms + (ULONGLONG)timeout_ms;
                ts.tv_sec  = (time_t)(target_ms / 1000);
                ts.tv_nsec = (long)((target_ms % 1000) * 1000000L);
            }
#else
            /* POSIX: 使用 gettimeofday (微秒粒度) */
            {
                struct timeval tv;
                gettimeofday(&tv, NULL);
                ts.tv_sec = tv.tv_sec + timeout_ms / 1000;
                ts.tv_nsec = (tv.tv_usec + (timeout_ms % 1000) * 1000) * 1000;
                if (ts.tv_nsec >= 1000000000L) {
                    ts.tv_sec++;
                    ts.tv_nsec -= 1000000000L;
                }
            }
#endif

            int ret = cnd_timedwait(&buf->cond, &buf->mutex, &ts);
            if (ret == thrd_timedout) {
                buf->underrun_count++;
                result = -1;
                goto done;
            }
        }
    }

    result = buf->read_idx;

done:
    mtx_unlock(&buf->mutex);
    return result;
}

void audio_buf_copy_slots(audio_buf_t *buf, int start_idx, int count,
                          int16_t *dst)
{
    int i;

    mtx_lock(&buf->mutex);

    for (i = 0; i < count; i++) {
        int slot_idx = SLOT_INDEX(start_idx + i);
        memcpy(dst + i * AUDIO_SLOT_SAMPLES,
               buf->slots[slot_idx].data,
               AUDIO_SLOT_BYTES);
    }

    mtx_unlock(&buf->mutex);
}

void audio_buf_advance_read(audio_buf_t *buf, int count)
{
    int i;

    mtx_lock(&buf->mutex);

    for (i = 0; i < count; i++) {
        int slot_idx = SLOT_INDEX(buf->read_idx);
        buf->slots[slot_idx].ready = 0;  /* 标记为已消费/空闲 */
        buf->read_idx++;
    }

    /* 通知生产者可能有空闲 slot (其实生产者不阻塞, 但保持一致性) */
    cnd_signal(&buf->cond);

    mtx_unlock(&buf->mutex);
}

/* ── 状态查询 ──────────────────────────────────────────────── */

int audio_buf_readable_count(audio_buf_t *buf)
{
    int count;
    mtx_lock(&buf->mutex);
    count = buf->write_idx - buf->read_idx;
    mtx_unlock(&buf->mutex);
    return count;
}

int audio_buf_writable_count(audio_buf_t *buf)
{
    int count;
    mtx_lock(&buf->mutex);
    count = AUDIO_BUF_SLOTS - (buf->write_idx - buf->read_idx);
    mtx_unlock(&buf->mutex);
    return count;
}

void audio_buf_reset(audio_buf_t *buf)
{
    mtx_lock(&buf->mutex);
    buf->read_idx = buf->write_idx;
    cnd_signal(&buf->cond);
    mtx_unlock(&buf->mutex);
}
