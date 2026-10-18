# main 组件 — 开源层 (接口/demo/录音) + 闭源推理库 libcrydetect_engine.a
#
# SRCS 相对本组件目录 (opensource/esp32s3/main/), "../../xxx.c"
# 指向 opensource/ 开源源码。
#
# 闭源部分 (mel 特征提取 + esp-dl 引擎 + 模型权重) 已打成预编译库
# ../lib/libcrydetect_engine.a, 公开头文件在 ../lib/include/。

idf_component_register(
    SRCS
        "main_esp32.c"
        "../audio_capture.c"

        # ── 公共层开源源码 (opensource/) ──
        # engine_pure_c.c 不编入: 其 2.4MB 静态缓冲会撑爆 8MB PSRAM,
        # 由 ENGINE_NO_PURE_C 宏在工厂里去掉对它的引用
        # engine_int8.c 不编入: ESP32 用 esp-dl 引擎 (闭源库内)
        # mel/fft/espdl 引擎/模型: 闭源, 见 ../lib/libcrydetect_engine.a
        "../../cry_detect.c"
        "../../alarm_strategy.c"
        "../../audio_buffer.c"
        "../../inference_engine.c"
        "../../tinycthread.c"
        "../../main_mic.c"

    INCLUDE_DIRS
        "../.."
        "../lib/include"    # 闭源库公开头文件 (engine_espdl.h / mel_spectrogram.h 等)

    REQUIRES
        espressif__esp-dl
        esp_driver_i2s
        esp_driver_gpio
        esp_timer
        esp_psram
        pthread

    PRIV_REQUIRES
        newlib
)

# 闭源推理库 (mel 特征提取 + esp-dl 引擎 + 模型权重, 见 README)
add_prebuilt_library(crydetect_engine
    "${CMAKE_CURRENT_SOURCE_DIR}/../lib/libcrydetect_engine.a"
    PRIV_REQUIRES espressif__esp-dl)
target_link_libraries(${COMPONENT_LIB} PUBLIC crydetect_engine)

# 编译宏: esp-dl 引擎 (main_esp32.c 显式传 -e espdl)
target_compile_definitions(${COMPONENT_LIB} PUBLIC
    ENGINE_ESPDL
    ENGINE_NO_PURE_C
    AUDIO_CAPTURE_ESP32
)
