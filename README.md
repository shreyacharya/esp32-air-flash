# esp32-air-flash

Program an ESP32 **over Wi-Fi, without a USB or UART cable**. After one cable flash, every
update is one command from the PC: it builds the firmware, uploads it to the board, waits
for the board to restart and checks the new version is running.

It uses Espressif's own over-the-air (OTA) update support in ESP-IDF: two app slots, the
new image is written to the slot that is not running, and the bootloader rolls back to the
old image if the new one does not report healthy.

Target: ESP32-S3 (ESP32-C3 builds too). ESP-IDF v5.4.1.

## Build

```bash
git clone --recursive git@github.com:shreyacharya/esp32-air-flash.git
cp sdkconfig.defaults.local.example sdkconfig.defaults.local   # Wi-Fi + upload token, never committed
idf.py -B build/esp32s3 -D SDKCONFIG=build/esp32s3/sdkconfig -D IDF_TARGET=esp32s3 build
```

Host tests: `cmake -S tests/host -B build/host && cmake --build build/host && ctest --test-dir build/host`,
and `python -m pytest tests/tools`.

_Status: work in progress — the upload server and the push tool follow._
