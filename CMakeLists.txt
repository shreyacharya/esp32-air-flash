# esp32-air-flash: ESP-IDF application, updated over Wi-Fi after one cable flash.
cmake_minimum_required(VERSION 3.16)

# Secrets (Wi-Fi, upload token) live in sdkconfig.defaults.local, which is never committed.
if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/sdkconfig.defaults.local")
    set(SDKCONFIG_DEFAULTS "sdkconfig.defaults;sdkconfig.defaults.local")
else()
    set(SDKCONFIG_DEFAULTS "sdkconfig.defaults")
endif()

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(esp32-air-flash)
