# soundSDK

**On-device sound AI SDK for embedded platforms.**

## Overview

soundSDK provides a complete on-device audio-to-event pipeline for embedded
platforms: audio capture, feature extraction, quantized model inference and
event/alarm logic. The whole pipeline is designed to run fully offline on
low-power MCUs.

## Goals

- **Nine sound models** — infant cry detection and eight additional sound
  classification models, unified under one inference and alarm framework.
- **Multiple platforms** — ESP32-S3, Hisilicon Hi3519, Ingenic T33 and further
  embedded targets; platform-specific audio capture and inference backends
  behind a common interface.
- **Real-time, fully offline** — no cloud dependency; detection latency and
  compute are bounded for continuous 24/7 operation.
- **Uniform API** — the same detection, alarm and event interface on every
  platform, so applications port without changing business logic.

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

## Third-party components

- tinycthread (zlib license)
- esp-dl (Apache-2.0, managed via idf_component.yml)
