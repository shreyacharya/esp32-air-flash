# How over-the-air updates work here

## Two app slots

```
0x9000   nvs        Wi-Fi calibration, settings
0xF000   otadata    which slot to boot, and the trial state of each image
0x11000  phy_init
0x20000  ota_0      app slot A  (1.875 MB)
0x200000 ota_1      app slot B  (1.875 MB)
```

The board always runs from one slot and writes an update into the other. The running
firmware is never touched, so an upload that fails half-way changes nothing: the board
keeps running and booting the old image.

## One upload, step by step

1. The PC sends `POST /update` with the token and the image.
2. Before writing anything, the board checks: no other upload running, the token, the
   length (must fit the slot), and the first 112 bytes: magic byte `0xE9`, the chip id
   (an ESP32-C3 image is refused by an ESP32-S3), and the app descriptor's project name
   (only esp32-air-flash firmware is accepted, because anything else could not take the
   next update over Wi-Fi).
3. The image is streamed into the other slot in 4 KB pieces. Sequential writes erase the
   flash just ahead of the data, so there is no long erase at the start.
4. `esp_ota_end` checks the image checksum and SHA-256. Only then does `otadata` point the
   bootloader at the new slot.
5. The board answers 200 and restarts 300 ms later.

## Rollback: the new image is on trial

```
written ──► NEW ──boot──► PENDING_VERIFY ──Wi-Fi + server up──► VALID   (kept)
                                │
                                ├─ 30 s without "healthy" ──► INVALID (or restart) ──► old image boots
                                └─ crash / reset while pending ──► ABORTED ──► old image boots
```

On the first update after a cable flash, otadata does not yet know the old slot is good,
so ESP-IDF refuses to mark the new image invalid; the board then simply restarts, and the
bootloader marks the unconfirmed image ABORTED and boots the old one.

One upload at a time: the board's HTTP server handles one request at a time, so a second
push during an upload gets no answer until the first finishes; push.py reports it as
"busy or not responding".

The new firmware counts as healthy only once it joined Wi-Fi and its upload server runs:
an image that cannot do that would lock the board out of cable-free updates, so it is
rolled back. `push.py` reports success only once `/version` shows the new version with
state `valid`.

## Why the first flash needs a cable

The board must already be running firmware that can receive updates, with this
partition table and a bootloader that knows about rollback. That first flash goes over
USB (`idf.py -p COMx flash`). Every flash after it can go over Wi-Fi.

## Where the time goes

| Step | Typical |
|---|---|
| Build (only the changed files) | 5–20 s, shown separately |
| Upload 1 MB over Wi-Fi, writing to flash as it arrives | 2–4 s |
| Restart, bootloader checks the image | ~0.5 s |
| Wi-Fi reconnect and DHCP | 1–3 s |
| `/version` answers `valid` | immediately after |

Wi-Fi power save is off on the board, so the radio stays awake during the upload.
_Measured values go in [results.md](results.md) after the bench run._
