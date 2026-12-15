# 14. Testing and status

[Docs index](README.md) · [ภาษาไทย](../th/14-testing-and-status.md)

We separate what has been **confirmed on a real board** from what has been **tested on a PC** (host tests, mocks,
simulators, the real web page in Chrome against a mock API, LVGL rendered on a PC). Please report your board results
in an issue — they move features from the right column to the left.

## 14.1 Summary by feature

| Feature | Version | Board-confirmed | PC-tested |
|---|---|---|---|
| Build + flash of the three cores (MTB 3.6, Windows, modus-shell) | 1.0+ | ✅ | ✅ |
| LCD + touch, six pages | 1.0+ | ✅ | ✅ |
| All sensors incl. BMM350 compass (after the I3C error-mask fix) | 1.0+ | ✅ | — |
| Vision: camera 5 fps, NPU detection 62 ms, 5.2 inferences/s | 1.0+ | ✅ (colour streaks remain) | ✅ bit-exact pre/post vs Python |
| Web dashboard | 1.0+ | ✅ | ✅ |
| Wi-Fi station + SoftAP | 1.0+ | ✅ | — |
| MQTT, TLS, commands, Home Assistant | 1.2.0 | 🔄 | ✅ |
| LittleFS + XIP guard, saved settings | 1.3.0 | 🔄 | ✅ |
| NTP clock | 1.3.0 | 🔄 | ✅ |
| Automation rules | 1.3.0 | 🔄 | ✅ |
| Thai text on the LCD | 1.3.0 | 🔄 | ✅ (LVGL 9.5 on a PC) |
| Node-RED flow pack + simulator | 1.3.0 | — | ✅ (Node-RED 5.0.10) |
| Edge AI (AI Studio), IMU at 50 Hz, gzip page | 1.4.0 | 🔄 | ✅ |
| Modbus RTU / RS-485 | 1.5.0 | 🔄 | ✅ |

✅ done · 🔄 waiting for a board run · — not applicable

## 14.2 Measured on the board (December 2026, ModusToolbox 3.6 on Windows)

- Build + flash of the three cores (after the mbed TLS configuration fix) with `tools/setup.sh`, `make build`, `make program`.
- LCD + touch, the Vision page with the camera: classification and detection work; NPU 62 ms (detection),
  5.2 inferences/s, camera 5 fps.
- Every sensor including the BMM350 compass.
- The camera image still shows some horizontal colour streaks; classification and detection still work.

## 14.3 Tested on a PC

- **Host test suite** (`bash tests/host/run.sh`, AddressSanitizer + UBSan): 235 checks for the CM33 services and 17 for
  the CM55 AI engine, plus AI parity — form encoding/decoding including Thai, rules (parsing, 10 error kinds with line
  numbers, hold/cool/WHEN IT ENDS, AND, `{variable}`, missing sensors, JSON), UTF-8-safe truncation, settings
  (batching, retry, overwrite, delete), time zones, reload after reboot, MQTT/rule permission checks, AI link and API,
  Modbus (frames match the XY-MD02 manual, CRC/exception/length errors, every data type, simulated bus with noise and
  missing echo, request/write/broadcast/FC16, scan, persistence, worst-case JSON 4 KB).
- **MQTT** against a simulated library: connect parameters (client id, will, user/password, SNI, CA), every publish as
  valid JSON, 16 command cases including wrong/too long/forbidden, Home Assistant entities and removal.
- **Edge AI:** features in C, JavaScript and Python agree (within 0.04 of tolerance); a model trained by the browser
  code gives probabilities on the board code that differ by < 0.000002; synthetic data (not real sensor data)
  classified 22/22; engine checks (rings, capture, timeouts, model load/reject, threshold); AI Studio end to end in
  Chrome against the mock (record 3 sources → train → deploy → live → export → reopen).
- **Vision:** `vision_pre.c` produces int8 input identical to Python byte for byte; C decode/NMS/top-k match numpy;
  Vela reports 100 % of ops on the NPU for both models.
- **Cross-builds** with `arm-none-eabi-gcc` and the library versions in `deps/`, linked with the BSP linker scripts.
  CM55 flash: ~112 KB free with both models. The XIP-guard parking function sits in ITCM and calls nothing outside
  it (checked in the disassembly). `app_shared_t` has the same layout on both cores.
- **Web page** in Chrome against `tools/dashboard_mock_server.py`; **Node-RED** 5.0.10 + Dashboard 2.0 v1.39.0 with a
  local broker and the simulator; **LCD** screens rendered with LVGL 9.5 on a PC (the screenshots in these docs).

## 14.4 What to check on a board next

1. Tunables: `PRESENCE_THRESHOLD` (radar.c), microphone gain (`CY_PDM_PCM_SEL_GAIN_5DB`), pitch/roll axes for your
   mounting.
2. Wi-Fi AP+STA: the setup network stops while joining and follows the router’s channel when re-enabled.
3. MQTT with TLS: heap during the handshake (~40–50 KB needed) — watch `heap_free` in the `[HB]` line.
4. Flash: `[FS] ...` at boot; first boot on a blank board formats the volume (a few seconds). Report
   `[FS] unavailable: ...` or a frozen screen when saving.
5. NTP: `[NTP] time ...` a few seconds after going online.
6. Edge AI: compute time (`infer_us` in `/api/ai`, estimated < 5 ms for sound), IMU axis orientation, radar ranges
   in the plots; real recordings are harder than the synthetic test data.
7. Modbus: *echo ok* with SW14 ON, XY-MD02 values match its display (exception 2 → try addresses 0/1), DE release
   timing after the last byte.

## 14.5 How to report a board result

Open an issue with the *Board test report* template: firmware version, what you tested, the serial log from boot,
and photos/screenshots if useful.

## 14.6 Known limitations

- **Flash writes** pause the CM55 briefly (LCD freezes < 1 s during a block erase) and wait while the NPU is busy —
  not for high-rate logging; send data out over MQTT/Node-RED instead.
- **Web page:** no login and no HTTPS — for lab/classroom networks.
- **BMM350** uses the nominal sensitivity (no OTP compensation): the heading is right, absolute µT values are approximate.
- **Not used yet:** speaker/audio codec, OPTIGA™ Trust M, USB host/device, CAN (shares pins with the camera), Bluetooth LE, deep sleep.
- **Vision:** some horizontal colour streaks remain (`CUEE_CAM_CLKRC=0x09` reduces them at half the fps; a permanent
  fix would re-arm the DMA from a descriptor chain instead of an interrupt). Camera at QVGA 320×240 (scaled 1.5× on
  the LCD); the web preview is 160×120 at ~5 fps; no image capture/upload; models change at build time only.
- **No deep sleep** (no LPTimer handed to FreeRTOS tickless idle) — simplicity first.
- **MQTT:** 3.1.1 over TCP/TLS only (no WebSocket, MQTT 5 or client certificates); telemetry at QoS 0.
- **Modbus:** master only, RTU only, not with the camera at the same time, one request per point, values not on the LCD.
- **Edge AI:** small dense networks on the CM55 CPU (not CNNs, not keyword spotting); one model per source; the
  dataset lives in the browser; *Record* slows other web requests by 1–2 s.
- **Rules:** two AND conditions per rule, no OR; SNTP without authentication.
- **Secrets:** Wi-Fi/MQTT passwords are stored unencrypted on flash (like most routers) — anyone holding the board and
  reading its flash can read them.
