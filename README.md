# esp32-air-flash

Program an ESP32 **over Wi-Fi, without a USB or UART cable**. After one cable flash, every
update is one command from the PC: it builds the firmware, uploads it to the board, waits
for the board to restart and checks the new version is running.

It uses Espressif's own over-the-air (OTA) update support in ESP-IDF: two app slots, the
new image is written to the slot that is not running, and the bootloader rolls back to the
old image if the new one does not report healthy.

Target: ESP32-S3 (ESP32-C3 builds too). ESP-IDF v5.4.1.

## How it works

```
 PC                                         ESP32 (on Wi-Fi)
 python tools/push.py --bump
   build ──► POST /update (image + token) ──► checks, writes the other app slot
                                               restarts into it
   poll GET /version  ◄────────────────────── new version, state "valid"
 "v0.1.4 running on ota_1 — 4.2 s"
```

If the new image does not come up healthy within 30 s, the bootloader goes back to the
old one by itself. Details: [docs/how-ota-works.md](docs/how-ota-works.md).

## Setup (once, with the cable)

```bash
git clone --recursive git@github.com:shreyacharya/esp32-air-flash.git
cd esp32-air-flash
cp sdkconfig.defaults.local.example sdkconfig.defaults.local   # Wi-Fi + upload token, never committed
idf.py -B build/esp32s3 -D SDKCONFIG=build/esp32s3/sdkconfig -D IDF_TARGET=esp32s3 build
idf.py -B build/esp32s3 -D SDKCONFIG=build/esp32s3/sdkconfig -p COM5 flash monitor
```

Expected: `esp32-air-flash 0.1.0 running from ota_0`, `got ip …`, `mdns: esp32-ota.local`,
`health: valid`. Unplug the cable; power the board from any USB charger.

## Every update after that (no cable)

From an ESP-IDF terminal on a PC on the same network:

```bash
python tools/push.py --bump                 # bump version, build, push, wait, verify
python tools/push.py --no-build             # push the image already built
python tools/push.py --host 192.168.1.50    # if esp32-ota.local does not resolve
```

| Exit | Meaning |
|---|---|
| 0 | new version running and marked valid |
| 2 | board not found, or busy with another upload |
| 3 | upload refused (token, size, not an esp32-air-flash image for this chip) |
| 4 | rolled back to the old version or slot |
| 5 | board did not come back, or the new image stayed on trial |

The board also answers `curl http://esp32-ota.local/version`.

## Tests

```bash
cmake -S tests/host -B build/host && cmake --build build/host && ctest --test-dir build/host   # upload rules (C)
python -m pytest tests/tools                                                                 # push.py vs a fake board
```

Results from the bench: [docs/results.md](docs/results.md).
