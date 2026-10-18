/**
 * inference_engine.c — 推理引擎工厂方法实现
 *
 * 根据字符串名称创建对应的推理引擎实例。
 * 新增引擎后端需:
 *   1. 添加 #include "engine_xxx.h" (用 #ifdef 保护)
 *   2. 在工厂方法中添加对应的 strcmp 分支 (用 #ifdef 保护)
 *
 * 设计原则: 不使用弱符号 fallback。
 *   每个引擎的可用性由 ENGINE_* 编译宏显式决定。
 *   引擎不可用时, inference_engine_available() 返回 0,
 *   inference_engine_create() 返回 NULL, 调用方必须显式处理。
 */

#include "inference_engine.h"
#include "config.h"
/* 本副本不含 pure_c 引擎 (闭源库只提供 espdl), 构建宏 ENGINE_NO_PURE_C
 * 恒定义, 下方 pure_c 分支不编译, 因此不需要 engine_pure_c.h */

/* ── 平台特定引擎头文件 ────────────────────────────────────── */
/* 每个平台只编译自己支持的引擎, 不提供 fallback */

#ifdef ENGINE_INT8
  #include "engine_int8.h"
#endif

#ifdef ENGINE_SVP_ACL
  #include "engine_svp_acl.h"
#endif

#ifdef ENGINE_MAGIK
  #include "engine_magik.h"
#endif

#ifdef ENGINE_ESPDL
  #include "crydetect_engine_api.h"   /* 闭源推理库公开接口 */
#endif

#include <string.h>
#include <stdlib.h>

/* ── 默认权重路径 ────────────────────────────────────────────── */

#ifndef DEFAULT_WEIGHT_PATH
#define DEFAULT_WEIGHT_PATH  "model_weights.bin"
#endif

/* ── 工厂方法 ──────────────────────────────────────────────── */

inference_engine_t *inference_engine_create(const char *type)
{
    return inference_engine_create_with_path(type, NULL);
}

inference_engine_t *inference_engine_create_with_path(const char *type,
                                                       const char *weight_path)
{
    const char *path;

    if (!type) return NULL;

    path = weight_path ? weight_path : DEFAULT_WEIGHT_PATH;

    /* ── pure_c: 纯 C 浮点实现, 所有平台可用 ──────────────────
     * ENGINE_NO_PURE_C: 内存受限平台 (ESP32-S3) 只编 int8, 不链接
     * pure_c 的 2.4MB 静态缓冲 */
#ifndef ENGINE_NO_PURE_C
    if (strcmp(type, "pure_c") == 0) {
        return engine_pure_c_create(path);
    }
#endif

    /* ── int8: 纯 C INT8 量化实现 (SDOT 加速) ──────────────── */
#ifdef ENGINE_INT8
    if (strcmp(type, "int8") == 0) {
        return engine_int8_create(path);
    }
#endif

    /* ── svp_acl: Hi3519DV500 SVP ACL NPU ───────────────────── */
#ifdef ENGINE_SVP_ACL
    if (strcmp(type, "svp_acl") == 0) {
        return engine_svp_acl_create(weight_path);
    }
#endif

    /* ── magik: T33 Magik NPU ──────────────────────────────── */
#ifdef ENGINE_MAGIK
    if (strcmp(type, "magik") == 0) {
        return engine_magik_create(weight_path);
    }
#endif

    /* ── espdl: ESP32-S3 esp-dl (模型内嵌, 忽略 weight_path) ── */
#ifdef ENGINE_ESPDL
    if (strcmp(type, "espdl") == 0) {
        return engine_espdl_create();
    }
#endif

    return NULL;
}

/* ── 可用性查询 ────────────────────────────────────────────── */

int inference_engine_available(const char *type)
{
    if (!type) return 0;

    /* pure_c: 始终可用 (纯 C 实现, 零依赖; 见 ENGINE_NO_PURE_C) */
#ifndef ENGINE_NO_PURE_C
    if (strcmp(type, "pure_c") == 0) {
        return 1;
    }
#endif

    /* int8: 需要 ENGINE_INT8 编译开关 */
#ifdef ENGINE_INT8
    if (strcmp(type, "int8") == 0) {
        return 1;
    }
#endif

    /* svp_acl: 需要 ENGINE_SVP_ACL 编译开关 */
#ifdef ENGINE_SVP_ACL
    if (strcmp(type, "svp_acl") == 0) {
        return 1;
    }
#endif

    /* magik: 需要 ENGINE_MAGIK 编译开关 */
#ifdef ENGINE_MAGIK
    if (strcmp(type, "magik") == 0) {
        return 1;
    }
#endif

    /* espdl: 需要 ENGINE_ESPDL 编译开关 */
#ifdef ENGINE_ESPDL
    if (strcmp(type, "espdl") == 0) {
        return 1;
    }
#endif

    return 0;
}
