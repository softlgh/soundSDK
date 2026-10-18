# soundSDK

**[中文版](README_zh-CN.md) | English**

**On-device sound AI SDK for embedded platforms.**

## Overview

soundSDK provides a unified audio-to-event pipeline for embedded platforms:
audio capture, feature extraction, quantized model inference and event/alarm
logic. The complete pipeline runs fully offline on low-power hardware and is
designed for continuous 24/7 operation.

## Goals

- **Nine sound detection models** sharing one inference and alarm framework.
- **Multiple embedded platforms** behind a common interface — platform-specific
  audio capture and inference backends, identical business logic.
- **Real-time, fully offline** — no cloud dependency, bounded latency and
  compute.
- **Uniform API** — applications port between platforms without changing
  detection, alarm or event handling code.

## Models

| Model | Detects | Positive label |
|---|---|---|
| cryDetect | infant crying | cry |
| snoreDetect | snoring | snoring |
| barkDetect | dog barking | barking |
| catDetect | cat meowing | cat |
| glassDetect | glass breaking | glass_break |
| alarmDetect | alarm sounds | alarm |
| screamDetect | human screaming | scream |
| knockDetect | knocking | knock |
| gunshotDetect | gunshots | gunshot |

## Platforms

The pipeline is plain C with a thin platform layer (audio capture + inference
backend), so porting to new targets is straightforward:

- Espressif ESP32-S3 / ESP32-P4 (ESP-IDF)
- Hisilicon Hi3519 / Hi3516 / Hi3559 (Linux)
- Ingenic T31 / T32 / T33 / X2000 (Linux)
- SigmaStar SSC series (Linux)
- Rockchip RV1106 / RV1109 / RK3566 (Linux)
- Allwinner V853 / R128 (Linux)
- Generic Linux (ARM / x86) and RTOS targets

## Pipeline

```
microphone / audio file
  → capture (16 kHz mono, 16-bit)
  → ring buffer (10 s) → sliding window (5 s)
  → mel spectrogram (225 × 225)
  → int8 quantized CNN inference
  → per-frame probability
  → alarm strategy (onset / offset events)
```

## Repository layout

```
opensource/
├── cry_detect.c/h             # cry detection public interface
├── alarm_strategy.c/h         # alarm strategy (onset/offset events)
├── audio_buffer.c/h           # audio ring buffer
├── inference_engine.c/h       # inference engine factory interface
├── config.h                   # compile-time constants
├── main.c                     # wav-file demo
├── main_mic.c                 # live-microphone demo
├── audio_capture.h            # audio capture interface
├── tinycthread.c/h            # third-party thread library (zlib license)
└── esp32s3/                   # ESP32-S3 project
    ├── CMakeLists.txt
    ├── sdkconfig / partitions.csv / dependencies.lock
    ├── audio_capture.c        # I2S capture implementation
    ├── main/
    │   ├── main_esp32.c       # firmware entry (app_main)
    │   └── CMakeLists.txt
    └── lib/
        ├── libcrydetect_engine.a       # prebuilt inference engine library
        └── include/crydetect_engine_api.h
```

## Build

Prerequisites: ESP-IDF v5.3.5, target chip esp32s3.

```bat
cd esp32s3
_idf.bat build
```

Third-party components (esp-dl etc.) are fetched from the component registry
according to `dependencies.lock` on the first build.
Build output: `esp32s3/build/cry_detect.bin`.

## Flash

```bat
_idf.bat -p COM4 flash
```

## Usage

- Live microphone mode (default entry): prints `CRY START` / `CRY END` events
  when crying is detected.
- WAV file mode: `main.c` is a file-input demo.

## Contact

- WeChat: **softlgh**
- Email: **3116009971@qq.com**

## License

Licensed under the **GNU General Public License v3.0 (GPL-3.0)**.

Commercial use is permitted, but any distributed derivative work must also be
released under GPL-3.0 — closed-source commercial distribution is not allowed.
See [LICENSE](LICENSE) for the full text.

Commercial licensing (closed-source use) is available upon request:
WeChat **softlgh** / email **3116009971@qq.com**.

## Third-party components

- tinycthread (zlib license)
- esp-dl (Apache-2.0, managed via idf_component.yml)
