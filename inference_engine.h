/**
 * inference_engine.h — 抽象推理引擎接口
 *
 * 设计目标: 将推理后端与业务逻辑（音频处理、回调）完全解耦。
 *
 * 支持的引擎类型 (通过工厂方法 inference_engine_create() 创建):
 *   "pure_c"  — 纯 C 浮点实现 (当前默认, 零依赖, 任何平台可运行)
 *   未来可扩展: "magik" (君正 NPU), "simd" (MIPS SIMD128 手写优化)
 *
 * 使用示例:
 *   inference_engine_t *eng = inference_engine_create("pure_c");
 *   eng->run(eng, mel_input, prob_output);
 *   eng->destroy(eng);
 */

#ifndef INFERENCE_ENGINE_H
#define INFERENCE_ENGINE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ── 推理引擎抽象结构体 ───────────────────────────────────── */

typedef struct inference_engine_s {
    /* 初始化引擎 (加载权重, 分配缓冲)
     * 返回 0 成功, <0 失败 */
    int  (*init)(struct inference_engine_s *self);

    /* 执行一次推理
     * @param input   输入数据指针, 长度 = input_size
     * @param output  输出数据指针, 长度 = output_size
     *                对于 cry 模型: output[0]=非哭声概率, output[1]=哭声概率
     * @return 0 成功, <0 失败 */
    int  (*run)(struct inference_engine_s *self, const float *input, float *output);

    /* 销毁引擎, 释放资源 */
    void (*destroy)(struct inference_engine_s *self);

    /* 引擎私有数据 (后端自行管理) */
    void *priv;

    /* 元信息 (只读) */
    const char *name;         /* 引擎名称, 如 "pure_c" */
    int         input_size;   /* 输入张量的元素总数 */
    int         output_size;  /* 输出张量的元素总数 */
} inference_engine_t;

/* ── 工厂方法 ──────────────────────────────────────────────── */

/**
 * 按名称创建推理引擎实例 (使用默认权重路径)
 *
 * @param type  引擎类型: "pure_c" (当前唯一支持)
 * @return      成功返回引擎指针, 失败返回 NULL
 *
 * 当前支持的 type:
 *   "pure_c"  — 纯 C float32 实现, 包含 BN 融合优化
 */
inference_engine_t *inference_engine_create(const char *type);

/**
 * 按名称创建推理引擎实例 (指定权重文件路径)
 *
 * @param type         引擎类型: "pure_c"
 * @param weight_path  权重文件路径, 传 NULL 使用默认 "model_weights.bin"
 * @return             成功返回引擎指针, 失败返回 NULL
 */
inference_engine_t *inference_engine_create_with_path(const char *type,
                                                       const char *weight_path);

/**
 * 检查指定类型的引擎是否可用 (编译进固件)
 */
int inference_engine_available(const char *type);

#ifdef __cplusplus
}
#endif

#endif /* INFERENCE_ENGINE_H */
