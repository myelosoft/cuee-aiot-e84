# 15. Troubleshooting

[Docs index](README.md) · [ภาษาไทย](../th/15-troubleshooting.md)

Start with the serial console (115200 8N1 on the KitProg3 port): the `[HB]` line every 10 s and the prefixed lines
usually name the problem.

## 15.1 Build and flash

| Symptom | Fix |
|---|---|
| modus-shell: `No such file or directory` with `C:\...` or `/c/...` | Use `/cygdrive/c/...` in modus-shell |
| `ModusToolbox tools_3.6 not found` | Install ModusToolbox 3.6, or pass `CUEE_MTB_VERSION=` |
| Build cannot find `mtb_shared/...` or a library | Run `bash tools/setup.sh`; if the workspace is not the parent folder, pass `CUEE_WORKSPACE=` |
| Cannot find `cy_mqtt_api.h` / `mtb_serial_memory.h` | A release added a library: run `bash tools/setup.sh` |
| CM33_NS: `MBEDTLS_PLATFORM_TIME_ALT defined, but not all prerequisites` | Use v1.2.0 or later (the Makefile forces the full mbed TLS config and ignores the sample configs in `wifi-core-.../configs`) |
| CM33_NS: implicit declaration error with GCC 14 | Use the latest release; in your own code, declare every function in a header |
| CM55: `region m55_nvm overflowed` | Models exceed 6 MB: `make build VISION_MODELS=det` (or `cls`) |
| `make program` cannot find the board | Use the KitProg3 USB port; update KitProg3 with `fw-loader --update-kp3` ([Getting started](01-getting-started.md#if-make-program-cannot-find-the-board)) |
| Screen dark after flashing | Unplug USB, wait 10 s, plug in again (backlight needs a cold start) |
| Board hangs when a debugger attaches | Do not attach while it runs; use the `[HB]` line |
| Flashing with `openocd` fails | Do not use it directly; the image spans external QSPI. Use `make program` |

## 15.2 Sensors and board I/O

| Symptom | Fix |
|---|---|
| `[SENS] I2C 1.8V bus: (nothing answered)` | The SCB0 bus is stuck: power-cycle the board |
| Compass X/Y/Z show `--` | Read the `[BMM350] ...` lines: `FAIL: chip ID=...` prints the last I3C status (`st`) and event (`ev`); `ev=0xFFFFFFFF` = timeout, no interrupt |
| CapSense does not respond | Turn **SW12** ON and restart |
| RGB matrix stays dark | Turn **SW11** ON (5 V for the matrix) |
| SW5 always 0 | The camera is running (P17.7 powers it) or Modbus is enabled |

## 15.3 Wi-Fi

| Symptom | Fix |
|---|---|
| Router on channel 12–13 not listed | Build with `CUEE_WIFI_COUNTRY=WHD_COUNTRY_THAILAND` |
| Phone loses the setup network while joining | Expected: one radio, one channel. It comes back if the join fails |
| Wi-Fi forgotten after a restart | The network is saved only after a **successful** join; look for `[CFG] save ... failed` |

## 15.4 Vision

| Symptom | Fix |
|---|---|
| “OV7675 not answering on I2C 0x21” | Camera cable/seating, board switches per the kit manual, or SW6 held down (= camera reset) |
| “camera found but no frames arrive” | Loose DVP cable, or something else drives P16 (CAN/mikroBUS) |
| Horizontal colour streaks | Known issue; try `CUEE_CAM_CLKRC=0x09` ([Vision](05-vision.md#horizontal-colour-streaks-known-issue)) |
| Odd colours / mirrored image | *R⇄B*, *Bytes*, *Mirror*, *Flip* |
| “model does not fit the tensor arena” | Model too large for the heap: smaller `--imgsz` in `pt2fw.py` |
| “Modbus/RS-485 uses the camera’s P17.5/P17.7” | Disable Modbus first (shared pins) |

## 15.5 MQTT

| Symptom | Fix |
|---|---|
| Stuck at `waiting for Wi-Fi` | The board is not joined to a router (MQTT does not run in setup-only mode) |
| `[MQTT] DNS: broker host not found` | Host typo or the router gives no DNS — try the IP address |
| `[MQTT] no answer / refused` (plain) | Wrong port; broker not listening on the LAN (Mosquitto 2.x needs `listener 1883` + `allow_anonymous true`); PC firewall; wrong user/password |
| `[MQTT] TLS or login failed` | Not a TLS port; broker CA not built in (upload it, or try *TLS (no verify)* to narrow it down); wrong user/password; low heap |
| Frequent disconnects on a public broker | Client id clash with someone else — set your own *client id* |

## 15.6 Storage and time

| Symptom | Fix |
|---|---|
| `[FS] unavailable: mount error ... (not formatted)` | The volume is unreadable and not safe to auto-format: press *Format flash* (deletes all files) |
| `[FS] CM55 never answered the XIP guard` | The CM55 is not running v1.3.0+ firmware: flash all three cores (`make program`) |
| Settings lost after restart | Look for `[CFG] save ... failed`; the Time & storage card must list the file under *saved* |
| Time card shows `waiting…` / `[NTP] cannot resolve` | UDP 123 blocked: try `time.google.com`, `th.pool.ntp.org` or a LAN NTP server |

## 15.7 Rules

| Symptom | Fix |
|---|---|
| A rule never fires | `now: --` on the card = the sensor does not answer; time-based rules need NTP first; look for `[RULE] ... fired` |
| Thai text shows as boxes on the LCD | Flash v1.3.0+ on both cores (the font is on the CM55) |

## 15.8 Edge AI

| Symptom | Fix |
|---|---|
| Record says `CM55 AI not running` | The CM55 is not running v1.4.0+: flash all three cores |
| `sensor sends no data` | That source is not working: Motion = BMI270, Sound = PDM mic, Radar = BGT60 (check their cards) |
| High training accuracy but wrong live guesses | Too few/similar samples: record more in real conditions, add an idle/other label, raise the threshold, use FOR in rules |

## 15.9 Modbus

See [Modbus → Troubleshooting](08-modbus.md#87-troubleshooting).

## 15.10 Still stuck?

Open an issue with the *Bug report* template and include the firmware version, what you did, what you expected,
and the serial log from boot.
