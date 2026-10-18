# 工程根 CMakeLists — 独立哭声检测固件 (ESP32-S3)
#
# 用法:
#   cd c/esp32s3
#   idf.py set-target esp32s3
#   idf.py build
#   idf.py flash monitor

cmake_minimum_required(VERSION 3.16)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(cry_detect)
