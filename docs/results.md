# Bench results

Board: ESP32-S3 (fill in: module and flash size). PC on the same Wi-Fi network.

## Three updates in a row, no cable

| Run | Command | Output |
|---|---|---|
| 1 | `python tools/push.py --bump` | _pending bench run_ |
| 2 | `python tools/push.py --bump` | |
| 3 | `python tools/push.py --bump` | |

Target: each "running" time under 10 s; the LED colour changes every time.

## Failure cases

| Case | How | Expected | Result |
|---|---|---|---|
| Wrong token | `--token wrong` | exit 3, `bad token`, version unchanged | |
| Wrong chip | push an esp32c3 build | exit 3, `not an app image for this chip` | |
| Rollback | build with `CONFIG_AIRFLASH_SELF_TEST_FAIL=y` | boots, stays `pending`, old version back after ~30 s; push.py exit 4 | |
| Interrupted | Ctrl-C half-way | board stays on the old version, log `aborted`, next push works | |
