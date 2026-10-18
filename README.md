# soundSDK

**[中文版](README_zh-CN.md) | English**

**On-device sound AI SDK for embedded platforms - real-time, fully offline sound event detection (TinyML / edge AI).**

**Online demo:** https://51tage.com/zh/demo?s=github

## Overview

soundSDK is an on-device **sound AI SDK** for embedded platforms. It provides a
unified audio-to-event pipeline - audio capture, feature extraction, quantized
model inference and alarm logic - running fully offline in real time on
low-power hardware, from MCUs to Linux SoCs.

The SDK covers **nine sound detection models**:

- **cryDetect** - infant crying detection
- **snoreDetect** - snoring detection
- **barkDetect** - dog barking detection
- **catDetect** - cat meowing detection
- **glassDetect** - glass breaking detection
- **alarmDetect** - alarm sound detection
- **screamDetect** - human screaming detection
- **knockDetect** - knocking detection
- **gunshotDetect** - gunshot detection

## Why soundSDK

- **Offline sound event detection** - all inference runs on-device; no cloud
  dependency, suitable for privacy-sensitive continuous 24/7 monitoring.
- **TinyML for microcontrollers** - int8 quantized CNN inference; about 50 ms
  per 1-second audio frame on ESP32-S3 (single core).
- **Real-time alarm events** - per-frame probability converted into onset/offset
  events by a configurable alarm strategy.
- **Portable C** - one detection and alarm API across embedded platforms;
  platform-specific audio capture and inference backends sit behind a thin layer.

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

**Currently open: ESP32-S3** (this repository, ESP-IDF v5.3).

Ports for other platforms are available **on request** - the pipeline is plain
C and adaptation is straightforward:

- Espressif ESP32-P4 (ESP-IDF)
- Hisilicon Hi3519 / Hi3516 / Hi3559 (Linux)
- Ingenic T31 / T32 / T33 / X2000 (Linux)
- SigmaStar SSC series (Linux)
- Rockchip RV1106 / RV1109 / RK3566 (Linux)
- Allwinner V853 / R128 (Linux)
- Generic Linux (ARM / x86) and RTOS targets

Contact for other platforms: WeChat **softlgh** / email **3116009971@qq.com**.

## Repository layout

```
opensource/
|-- cry_detect.c/h             # cry detection public interface
|-- alarm_strategy.c/h         # alarm strategy (onset/offset events)
|-- audio_buffer.c/h           # audio ring buffer
|-- inference_engine.c/h       # inference engine factory interface
|-- config.h                   # compile-time constants
|-- main.c                     # wav-file demo
|-- main_mic.c                 # live-microphone demo
|-- audio_capture.h            # audio capture interface
|-- tinycthread.c/h            # third-party thread library (zlib license)
`-- esp32s3/                   # ESP32-S3 project
    |-- CMakeLists.txt
    |-- sdkconfig / partitions.csv / dependencies.lock
    |-- audio_capture.c        # I2S capture implementation
    |-- main/
    |   |-- main_esp32.c       # firmware entry (app_main)
    |   `-- CMakeLists.txt
    `-- lib/
        |-- libcrydetect_engine.a       # prebuilt inference engine library
        `-- include/crydetect_engine_api.h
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

## FAQ

**What is soundSDK?**
soundSDK is an on-device sound AI SDK for embedded platforms: audio capture,
mel-spectrogram features, int8 quantized CNN inference and alarm event logic,
fully offline.

**Which sound models does soundSDK include?**
Nine models: cryDetect (infant crying), snoreDetect, barkDetect, catDetect,
glassDetect, alarmDetect, screamDetect, knockDetect and gunshotDetect.

**Which platforms are supported?**
ESP32-S3 is open in this repository. Ports for ESP32-P4, Hisilicon Hi3519
series, Ingenic T33 series, SigmaStar, Rockchip, Allwinner and generic
Linux/RTOS targets are available on request.

**Is soundSDK open source?**
The ESP32-S3 platform code is released under GPL-3.0. Closed-source commercial
licensing is available upon request.

## Contact

- WeChat: **softlgh**
- Email: **3116009971@qq.com**

## License

Licensed under the **GNU General Public License v3.0 (GPL-3.0)**.

Commercial use is permitted, but any distributed derivative work must also be
released under GPL-3.0 - closed-source commercial distribution is not allowed.
See [LICENSE](LICENSE) for the full text.

Commercial licensing (closed-source use) is available upon request:
WeChat **softlgh** / email **3116009971@qq.com**.

## Third-party components

- tinycthread (zlib license)
- esp-dl (Apache-2.0, managed via idf_component.yml)
