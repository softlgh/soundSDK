/**
 * crydetect_engine_api.h — 闭源推理库 libcrydetect_engine.a 公开接口
 *
 * 只包含开源代码编译所需的最小声明:
 *   - mel 特征提取接口 (cry_detect.c / main.c 使用)
 *   - esp-dl 引擎工厂声明 (inference_engine.c 使用)
 *
 * 不包含算法内部细节 (mel 计算参数、FFT、滤波器表、引擎实现)。
 */

#ifndef CRYDETECT_ENGINE_API_H
#define CRYDETECT_ENGINE_API_H

#include <stdint.h>

#include "inference_engine.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ── 接口契约宏 (调用方必需, 非算法参数) ─────────────────────── */

#define MEL_FRAME_SEC   5       /* 每帧检测窗长 (秒) */
#define MEL_SR          16000   /* 输入采样率 (Hz) */
#define MEL_IMG_ROWS    225     /* mel 谱高度 */
#define MEL_IMG_COLS    225     /* mel 谱宽度 (帧数) */
#define MEL_IN_SAMPLES  79875   /* 5 秒输入窗的采样数 */

/* ── mel 特征提取 (不透明上下文) ─────────────────────────────── */

struct mel_spec_ctx_s;

typedef struct mel_spec_ctx_s {
    void *priv;
} mel_spec_ctx_t;

int  mel_spec_init(mel_spec_ctx_t *ctx);
int  mel_spec_compute(mel_spec_ctx_t *ctx, const int16_t *pcm, float *mel_out);
void mel_spec_deinit(mel_spec_ctx_t *ctx);
void mel_spec_stream_reset(mel_spec_ctx_t *ctx);

/* ── esp-dl 引擎工厂 (inference_engine.c 使用) ───────────────── */

inference_engine_t *engine_espdl_create(void);

#ifdef __cplusplus
}
#endif

#endif /* CRYDETECT_ENGINE_API_H */
