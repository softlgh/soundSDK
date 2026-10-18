/**
 * config.h — 编译期常量配置
 *
 * 两维宏由构建脚本直接传入，不在此文件中推导:
 *   录音: AUDIO_CAPTURE_MPP / AUDIO_CAPTURE_IMP / AUDIO_CAPTURE_FILE
 *   引擎: ENGINE_PURE_C / ENGINE_SVP_ACL / ENGINE_MAGIK
 *
 * 此文件只定义:
 *   1. 公共音频参数 (所有平台相同)
 *   2. 录音设备相关参数 (由 AUDIO_CAPTURE_* 决定)
 *   3. 工具宏
 */

#ifndef CONFIG_H
#define CONFIG_H

/* ══════════════════════════════════════════════════════════════════
 *  1. 公共音频参数 (与模型训练时一致, 不可修改)
 * ════════════════════════════════════════════════════════════════ */

#define CRY_SAMPLE_RATE     16000   /* 16kHz 采样率 */
#define CRY_BIT_WIDTH       16      /* 16bit 精度 */
#define CRY_SOUND_MODE      1       /* 单声道 */
#define CRY_FRAME_TIME_SEC  5       /* 每帧 5 秒 */
#define CRY_FRAME_STEP_SEC  1       /* 步长 1 秒 (4秒重叠) */
#define AI_CHN_ID           0       /* 音频输入通道 ID */

/* ══════════════════════════════════════════════════════════════════
 *  2. 录音设备参数 (由 AUDIO_CAPTURE_* 决定)
 * ════════════════════════════════════════════════════════════════ */

#ifdef AUDIO_CAPTURE_MPP
  /* Hi3519DV500 MPP 音频帧配置 */
  #define AI_DEV_ID            0
  #define MPP_FRM_NUM          20
  #define MPP_NUM_PER_FRM      160     /* 10ms @ 16kHz */
  #define MPP_CHN_CNT          2       /* STEREO: 左声道静音, 右声道接麦克风 */
#endif

#ifdef AUDIO_CAPTURE_IMP
  /* T23/T33 IMP 音频帧配置 */
  #define AI_DEV_ID            1
  #define AI_FRM_NUM           20
  #define AI_NUM_PER_FRM       640     /* 40ms @ 16kHz */
  #define IMP_AUDIO_RECORD_FILE   "/tmp/cry_record.pcm"
#endif

#ifdef AUDIO_CAPTURE_FILE
  /* PC 文件模拟 */
  #define AI_DEV_ID            0
#endif

/* ══════════════════════════════════════════════════════════════════
 *  3. 默认引擎与录音后端 (由构建脚本传入的宏决定)
 * ════════════════════════════════════════════════════════════════ */

#if defined(ENGINE_SVP_ACL)
  #define DEFAULT_ENGINE  "svp_acl"
#elif defined(ENGINE_MAGIK)
  #define DEFAULT_ENGINE  "magik"
#elif defined(ENGINE_INT8)
  #define DEFAULT_ENGINE  "int8"
#elif defined(ENGINE_ESPDL)
  #define DEFAULT_ENGINE  "espdl"
#else
  #define DEFAULT_ENGINE  "pure_c"
#endif

#if defined(AUDIO_CAPTURE_MPP)
  #define DEFAULT_CAPTURE "mpp"
#elif defined(AUDIO_CAPTURE_IMP)
  #define DEFAULT_CAPTURE "imp"
#else
  #define DEFAULT_CAPTURE "file"
#endif

/* ══════════════════════════════════════════════════════════════════
 *  4. 工具宏
 * ════════════════════════════════════════════════════════════════ */

#ifdef _MSC_VER
  #define FORCE_INLINE  __forceinline static
  #define ALIGNED(x)    __declspec(align(x))
  #define LIKELY(x)     (x)
  #define UNLIKELY(x)   (x)
#else
  #define FORCE_INLINE  __attribute__((always_inline)) static inline
  #define ALIGNED(x)    __attribute__((aligned(x)))
  #define LIKELY(x)     __builtin_expect(!!(x), 1)
  #define UNLIKELY(x)   __builtin_expect(!!(x), 0)
#endif
#define UNUSED(x)     (void)(x)

/* ══════════════════════════════════════════════════════════════════
 *  5. 大静态缓冲存放属性 (推理引擎的大缓冲 >100KB)
 *
 * ESP-IDF (ESP32-S3): 放 PSRAM (.ext_ram.bss), 需配合
 *   CONFIG_SPIRAM_ALLOW_BSS_SEG_EXTERNAL_MEMORY=y
 * 其他平台: 无属性 (默认 .bss)
 * ════════════════════════════════════════════════════════════════ */

#if defined(IDF_VER)
  #include "esp_attr.h"
  #define ENGINE_BUF_ATTR  EXT_RAM_BSS_ATTR
#else
  #define ENGINE_BUF_ATTR
#endif

#endif /* CONFIG_H */
