# soundSDK

[![License: GPL-3.0](https://img.shields.io/badge/License-GPL--3.0-blue.svg)](LICENSE)
![Platform: ESP32-S3](https://img.shields.io/badge/Platform-ESP32--S3-red.svg)
![ESP-IDF v5.3](https://img.shields.io/badge/ESP--IDF-v5.3-green.svg)

**[中文版](README_zh-CN.md) | English**

**soundSDK — Offline Sound Recognition SDK for Edge Devices. Real-time, fully offline sound event detection (TinyML / edge AI).**

**Online demo:** [https://51tage.com/demo](https://51tage.com/demo?s=github)

## Demo

ESP32-S3 (ESP-IDF v5.3) driving a 1.54" LCD with live microphone input:

| Idle - no crying (score 0.00) | Crying detected (score 0.96) |
|---|---|
| <img src="docs/images/esp32s3-idle.jpg" width="360" alt="ESP32-S3 idle state"> | <img src="docs/images/esp32s3-cry-detected.jpg" width="360" alt="ESP32-S3 crying detected"> |

<img src="docs/images/cryDetect-demo.webp" width="360" alt="ESP32-S3 cry detection demo (animated)">

▶ **[Full video with sound (mp4, 1.5 MB)](docs/images/cryDetect-demo.mp4)**

📖 **Guides:** [https://51tage.com/blog](https://51tage.com/blog?s=github)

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

| Model | Detects | Positive label | Accuracy |
|---|---|---|---|
| cryDetect | infant crying | cry | 97.2% |
| snoreDetect | snoring | snoring | 96.5% |
| barkDetect | dog barking | barking | 96.0% |
| catDetect | cat meowing | cat | 95.5% |
| glassDetect | glass breaking | glass_break | 96.5% |
| alarmDetect | alarm sounds | alarm | 96.0% |
| screamDetect | human screaming | scream | 95.5% |
| knockDetect | knocking | knock | 95.0% |
| gunshotDetect | gunshots | gunshot | 95.8% |

Model size: **0.2–1 MB** (int8 quantized). Accuracy figures are from our internal test set.

## Use cases

- **Smart security & NVR** - glass break, gunshot and alarm detection for cameras and recorders
- **Baby monitoring** - infant cry alerts for baby monitors and in-car child presence detection
- **Elderly care** - scream / help-call detection for senior living safety
- **School safety** - abnormal sound alerts (scream, gunshot) for campus monitoring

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

Contact for other platform ports — see [Contact](#contact).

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

Minimal integration - feed 16 kHz mono PCM in any chunk size:

```c
#include "cry_detect.h"

static void on_onset(float t, void *u) { printf("CRY START @ %.2fs\n", t); }
static void on_offset(const cry_detect_event_t *ev, void *u) {
    printf("CRY END %.2f-%.2fs (conf %.2f)\n",
           ev->start_time, ev->end_time, ev->confidence);
}

cry_detect_t *d = cry_detect_create(NULL, NULL, NULL, NULL); /* default engine/model/alarm */
cry_detect_set_listener(d, NULL, on_onset, on_offset, NULL);
cry_detect_start(d);
/* your audio source: mic / wav / network stream */
cry_detect_feed(d, pcm, num_samples);   /* const int16_t *, int num_samples */
cry_detect_stop(d);
cry_detect_destroy(d);
```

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
- Email: **tage-tech@qq.com**

## License

Licensed under the **GNU General Public License v3.0 (GPL-3.0)**.

Commercial use is permitted, but any distributed derivative work must also be
released under GPL-3.0 - closed-source commercial distribution is not allowed.
See [LICENSE](LICENSE) for the full text.

Commercial licensing (closed-source use) is available upon request —
see [Contact](#contact).

## Third-party components

- tinycthread (zlib license)
- esp-dl (Apache-2.0, managed via idf_component.yml)

---

If soundSDK helps you, please ⭐ star this repo - it helps others find it.
