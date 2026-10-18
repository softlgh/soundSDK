# soundSDK

**On-device sound AI SDK for embedded platforms.**

## About

soundSDK is an on-device sound AI SDK for embedded platforms: audio capture,
feature extraction, quantized model inference and alarm logic, running fully
offline on low-power MCUs.

The first model shipped in this repository is **real-time infant cry detection**
on ESP32-S3:

- I2S digital microphone → 10-second ring buffer → 5-second sliding window
- Mel-spectrogram features (225×225) → esp-dl int8 quantized CNN
- Per-frame cry probability → onset/offset alarm events
- 1.54" TFT status UI (smiley face when quiet, animated crying face on detection)

Performance: ~570 ms per inference for 1 second of audio (single core).

The SDK is being extended to nine sound models across multiple embedded
platforms (ESP32-S3, Hisilicon Hi3519, Ingenic T33, ...).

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
