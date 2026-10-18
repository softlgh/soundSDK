# cry_detect — 婴儿哭声检测 (ESP32-S3)

基于 ESP32-S3 的实时哭声检测固件: I2S 数字麦克风采集 → 5 秒滑窗 mel 特征 →
esp-dl int8 模型推理 → 报警事件 (onset/offset)。

## 目录结构

```
opensource/
├── cry_detect.c/h             # 哭声识别调用接口
├── alarm_strategy.c/h         # 报警策略 (onset/offset 事件)
├── audio_buffer.c/h           # 音频环形缓冲
├── inference_engine.c/h       # 推理引擎工厂接口
├── config.h                   # 编译期常量配置
├── main.c                     # wav 文件 demo
├── main_mic.c                 # 实时麦克风 demo
├── audio_capture.h            # 录音接口
├── tinycthread.c/h            # 第三方线程库 (zlib 协议)
└── esp32s3/                   # ESP32-S3 工程
    ├── CMakeLists.txt
    ├── sdkconfig / partitions.csv / dependencies.lock
    ├── audio_capture.c        # I2S 录音实现
    ├── main/
    │   ├── main_esp32.c       # 固件入口 app_main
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

烧录:

```bat
_idf.bat -p COM4 flash
```

## 使用

- 实时麦克风模式 (默认入口): 检测到哭声时输出 `CRY START` / `CRY END` 事件。
- wav 文件模式: `main.c` 为文件输入 demo。

## 第三方组件

- tinycthread (zlib 协议)
- esp-dl (Apache-2.0, 由 idf_component.yml 管理)
