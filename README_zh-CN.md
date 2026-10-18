# soundSDK

**English | [中文版](README_zh-CN.md)**

**面向嵌入式平台的端侧声音 AI SDK。**

## 项目介绍

soundSDK 为嵌入式平台提供统一的"音频到事件"处理管道: 音频采集、特征提取、
量化模型推理与事件/报警逻辑。整条管道完全离线运行在低功耗硬件上, 面向
7×24 小时连续工作场景设计。

## 目标

- **九大声音检测模型**, 共享同一套推理与报警框架。
- **多个嵌入式平台**统一接口 — 平台相关的采集与推理后端, 业务逻辑完全一致。
- **实时、完全离线** — 无云依赖, 延迟与算力可控。
- **统一 API** — 应用跨平台移植时无需改动检测、报警与事件处理代码。

## 支持模型

| 模型 | 检测内容 | 正类标签 |
|---|---|---|
| cryDetect | 婴儿哭声 | cry |
| snoreDetect | 鼾声 | snoring |
| barkDetect | 狗叫 | barking |
| catDetect | 猫叫 | cat |
| glassDetect | 玻璃破碎 | glass_break |
| alarmDetect | 报警声 | alarm |
| screamDetect | 尖叫 | scream |
| knockDetect | 敲击 | knock |
| gunshotDetect | 枪声 | gunshot |

## 支持平台

整条管道为纯 C 实现, 平台差异仅在薄薄一层适配 (音频采集 + 推理后端),
适配新平台非常简单:

- 乐鑫 ESP32-S3 / ESP32-P4 (ESP-IDF)
- 海思 Hi3519 / Hi3516 / Hi3559 (Linux)
- 君正 T31 / T32 / T33 / X2000 (Linux)
- 星宸 SigmaStar SSC 系列 (Linux)
- 瑞芯微 RV1106 / RV1109 / RK3566 (Linux)
- 全志 V853 / R128 (Linux)
- 通用 Linux (ARM / x86) 与 RTOS 平台

## 处理流程

```
麦克风 / 音频文件
  → 采集 (16 kHz 单声道, 16-bit)
  → 环形缓冲 (10 秒) → 滑动窗口 (5 秒)
  → Mel 频谱特征 (225 × 225)
  → int8 量化 CNN 推理
  → 逐帧概率
  → 报警策略 (起始 / 结束事件)
```

## 目录结构

```
opensource/
├── cry_detect.c/h             # 哭声检测公开接口
├── alarm_strategy.c/h         # 报警策略 (起始/结束事件)
├── audio_buffer.c/h           # 音频环形缓冲
├── inference_engine.c/h       # 推理引擎工厂接口
├── config.h                   # 编译期常量
├── main.c                     # wav 文件 demo
├── main_mic.c                 # 实时麦克风 demo
├── audio_capture.h            # 音频采集接口
├── tinycthread.c/h            # 第三方线程库 (zlib 协议)
└── esp32s3/                   # ESP32-S3 工程
    ├── CMakeLists.txt
    ├── sdkconfig / partitions.csv / dependencies.lock
    ├── audio_capture.c        # I2S 采集实现
    ├── main/
    │   ├── main_esp32.c       # 固件入口 (app_main)
    │   └── CMakeLists.txt
    └── lib/
        ├── libcrydetect_engine.a       # 预编译推理引擎库
        └── include/crydetect_engine_api.h
```

## 构建

前置条件: ESP-IDF v5.3.5, 目标芯片 esp32s3。

```bat
cd esp32s3
_idf.bat build
```

首次构建会按 `dependencies.lock` 从组件仓库联网拉取 esp-dl 等第三方组件。
构建产物: `esp32s3/build/cry_detect.bin`。

## 烧录

```bat
_idf.bat -p COM4 flash
```

## 使用

- 实时麦克风模式 (默认入口): 检测到哭声时输出 `CRY START` / `CRY END` 事件。
- wav 文件模式: `main.c` 为文件输入 demo。

## 联系方式

- 微信: **softlgh**
- 邮箱: **3116009971@qq.com**

## 许可证

本项目采用 **GNU 通用公共许可证 v3.0 (GPL-3.0)**。

允许商业使用, 但分发衍生作品时必须同样以 GPL-3.0 开源 — 不允许闭源商业分发。
完整文本见 [LICENSE](LICENSE)。

如需**闭源商业授权**, 请联系: 微信 **softlgh** / 邮箱 **3116009971@qq.com**。

## 第三方组件

- tinycthread (zlib 协议)
- esp-dl (Apache-2.0, 由 idf_component.yml 管理)
