# opensource — 哭声检测推理端开源副本

本目录是 `c/` 主开发目录推理部分的**开源副本快照**，用于逐步对外开源推理端代码。

**主开发在 `c/` 目录，本副本不反向同步。** 每次对外开源新版本时，
从 `c/` 重新拷贝生成快照并更新本 README 的版本记录。

## 目录结构

```
opensource/
├── README.md                  # 本说明
├── cry_detect.c/h             # 哭声识别调用接口 (开源)
├── alarm_strategy.c/h         # 报警策略 (开源)
├── audio_buffer.c/h           # 音频环形缓冲 (开源)
├── inference_engine.c/h       # 推理引擎工厂接口 (开源)
├── config.h                   # 编译期常量配置 (开源)
├── main.c                     # wav 文件 demo (开源)
├── main_mic.c                 # 实时麦克风 demo (开源)
├── audio_capture.h            # 录音接口 (开源)
├── tinycthread.c/h            # 第三方线程库 (开源, zlib 协议)
└── esp32s3/                   # ESP32-S3 平台工程 (开源)
    ├── CMakeLists.txt         # 工程根
    ├── _idf.bat               # 构建包装脚本
    ├── sdkconfig / partitions.csv / dependencies.lock
    ├── audio_capture.c        # I2S 录音实现 (开源)
    ├── main/                  # main 组件 (开源)
    │   ├── main_esp32.c       # 固件入口 app_main
    │   └── CMakeLists.txt     # 链接闭源库 libcrydetect_engine.a
    └── lib/                   # 闭源推理库 (不开源, 只交付产物)
        ├── libcrydetect_engine.a   # 预编译静态库 (esp32s3)
        └── include/                # 库的公开接口头 (仅 1 个)
            └── crydetect_engine_api.h
```

## 开源 / 闭源边界

**开源**：哭声识别调用接口（cry_detect）、报警策略、音频缓冲、
推理引擎工厂、录音接口与 ESP32 实现、demo（main / main_mic）。

**闭源**（打成 `esp32s3/lib/libcrydetect_engine.a`，不提供源码）：

| 内容 | 说明 |
|---|---|
| mel_spectrogram / mel_filterbank / kiss_fft | Mel 特征提取算法 |
| engine_espdl | esp-dl 推理引擎实现 |
| model_espdl_embedded | 模型权重数据 (int8, 内嵌 flash) |

闭源库对开源代码只暴露 **1 个公开接口头**
`lib/include/crydetect_engine_api.h`，内容仅为编译必需的最小声明
（mel 的 4 个函数 + 5 个契约宏 + esp-dl 引擎工厂声明），
不含任何算法内部细节（mel 计算参数、FFT、滤波表、引擎实现头）。

注意：闭源代码函数签名变更时，需手工同步该接口头
（`_pack_lib.py` 只重打 .a，不覆盖接口头）。

## 构建方法

前置条件：已安装 ESP-IDF v5.3.5，工具链在 `F:\c_soft\Espressif`。

```bat
cd esp32s3
_idf.bat build
```

首次构建会按 `dependencies.lock` 从组件仓库联网拉取 esp-dl 等
第三方组件（版本已锁定，与闭源库编译环境一致）。构建产物：
`esp32s3/build/cry_detect.bin`，烧录命令 `_idf.bat flash`。

## 闭源库更新方法

模型或闭源代码更新后（在主工程 `c/esp32s3` 重新构建通过后），
在主工程目录执行：

```bat
python _pack_lib.py
```

脚本从主工程最新 build 产物提取 6 个 .obj 重新打包
`libcrydetect_engine.a`，并同步公开头文件到 `lib/include/`。

## 版本记录

| 版本 | 日期 | 内容 |
|---|---|---|
| v1 | 2026-10-17 | 首个开源快照: 调用接口 + demo + 录音 + ESP32 实现; mel/引擎/模型闭源 (mixup7 模型) |
