# 3. Architecture

[Docs index](README.md) · [ภาษาไทย](../th/03-architecture.md)

## 3.1 Design goals

1. **Open and our own.** All application code is C in this repository, built with ModusToolbox, Infineon’s open
   libraries, FreeRTOS, lwIP, mbed TLS and LVGL 9, so every layer can be read, changed and taught.
2. **One owner per bus.** Each bus belongs to exactly one core, so there are no cross-core locks and one core
   can never stall the other.
3. **Configurable without code.** Wi-Fi, MQTT, rules, Modbus points and AI models are set from the web page or
   the screen and saved to flash.
4. **Testable without a board.** The CM33 services and the CM55 AI engine compile on a PC with mocks.

## 3.2 The three cores

```
                    ┌───────────────────────── PSoC Edge E84 ─────────────────────────┐
 USB-UART 115200 ◄──┤ CM33 Secure ──► CM33 Non-secure (FreeRTOS)      CM55 (FreeRTOS) │
                    │  (boot only)    ├ sensor_hub  50 Hz             ├ GFX task: LVGL │
  BMI270 0x68 ─┐    │                 │  BMI270 DPS368 SHT40 (SCB0)   │  display+touch │
  DPS368 0x77 ─┼ SCB0 1.8 V ─────────►│  BMM350 (I3C)                 │  CapSense 0x08 │◄─ SCB5 3.3 V
  SHT40  0x44 ─┘    │                 │  pots (SAR), buttons, LEDs    │  RGB mtx 0x10  │
  BMM350 I3C ──────►│                 ├ net_manager (Wi-Fi STA/AP)    ├ radar (SCB3)   │◄─ BGT60TR13C
  CYW55513 SDIO ───►│                 ├ web_server :80 (lwIP)         ├ mic (PDM ch3)  │◄─ PDM mic
  MQTT broker ◄────►│                 ├ mqtt_client (TCP / TLS)       ├ vision task    │◄─ OV7675 DVP
  NTP server  ◄────►│                 ├ time_sync (SNTP → RTC)        │  + Ethos-U55   │
  RS-485 (SCB7) ◄──►│                 ├ modbus (RTU master)           ├ ai task        │
  QSPI flash  ◄────►│                 ├ rules (every 250 ms)          ├ app_core       │
                    │                 ├ storage / settings (LittleFS) └ xip_guard (ITCM)│
                    │                 ├ ai_link (models ↔ flash)                        │
                    │                 └ cmd_router                                      │
                    │                     ▲     shared SOCMEM (app_shared.h)    ▲       │
                    │                     └── seqlock blocks + 2 command rings ─┘       │
                    └──────────────────────────────────────────────────────────────────┘
```

| Core | Responsibility | Source |
|---|---|---|
| CM33 secure | Secure boot, TrustZone set-up, jumps to the non-secure image (Infineon’s standard flow) | `proj_cm33_s/` |
| CM33 non-secure | SoM sensors, pots/buttons/LEDs, Wi-Fi, web server, MQTT, NTP, rules, Modbus, flash file system, AI model storage | `proj_cm33_ns/` |
| CM55 | Display + touch (LVGL), CapSense, RGB matrix, radar, microphone, camera + NPU (Vision), Edge AI inference | `proj_cm55/` |

## 3.3 Bus ownership

| Bus | Devices | Owner |
|---|---|---|
| SCB0 I2C 1.8 V | BMI270, DPS368, SHT40 | CM33 (`sensor_hub`) |
| I3C | BMM350 | CM33 |
| SDIO | CYW55513 Wi-Fi | CM33 |
| SCB7 UART | RS-485 transceiver | CM33 (`modbus`) |
| SMIF (QSPI) | Flash file system writes | CM33 (with the XIP guard) |
| SCB5 I2C 3.3 V | Touch, CapSense, RGB matrix, camera SCCB | CM55 — **GFX task only** |
| SCB3 SPI | BGT60TR13C radar | CM55 |
| PDM | Microphone | CM55 |
| DVP + DMA | OV7675 camera | CM55 |

When you add a device, find its bus first, then write the driver on the core that owns that bus.

## 3.4 Shared memory

The cores talk only through a fixed-address shared memory block described in
[`shared/include/app_shared.h`](../../shared/include/app_shared.h):

- **One writer per block.** Each block (sensor snapshot, CM55 status, vision results, AI results, IMU ring, …) is
  written by exactly one core and read by the other. A **sequence lock** stops the reader from seeing half-written data.
- **Two command rings.** CM33 → CM55 carries commands such as “change LCD page”, “show toast”, “start camera”,
  “load AI model”; CM55 → CM33 carries requests from the touch UI, e.g. “join this Wi-Fi”.
- **AI exchange buffer (128 KB).** Moves AI models and captured raw samples between the cores.
- **No cache maintenance.** The BSP already maps the region as non-cacheable on the CM55.
- **Version check.** `APP_SHARED_VERSION` is bumped whenever a structure changes; each core refuses to use a block
  written by a different version, so a half-updated board fails clearly instead of reading garbage.

## 3.5 Main tasks

| Core | Task / module | Period / trigger | Job |
|---|---|---|---|
| CM33 | `sensor_hub` | 20 ms (IMU, pots, buttons); 1 s (DPS368, SHT40) | Read SoM sensors, publish the snapshot |
| CM33 | `net_manager` | events | Station join/retry, SoftAP, scan |
| CM33 | `web_server` | requests | HTTP server on port 80, gzip dashboard, JSON API |
| CM33 | `mqtt_client` | events + telemetry interval | Connect, publish, receive commands, Home Assistant discovery |
| CM33 | `time_sync` | hourly | SNTP → RTC |
| CM33 | `rules` | 250 ms | Evaluate automation rules, run actions |
| CM33 | `modbus` | per point (default 2 s) | Poll Modbus points, run requests |
| CM33 | `settings` / `storage` | on change, batched 0.5 s | Save configuration to LittleFS through the XIP guard |
| CM33 | `ai_link` | on demand, at boot | Send models to the CM55, save/reload them |
| CM55 | GFX task | LVGL timer loop | LVGL, touch, CapSense, RGB matrix, camera SCCB |
| CM55 | `radar`, `mic` | frames | Levels for the UI, raw windows for Edge AI |
| CM55 | `vision` | camera frames | Pre-process, NPU inference, decode/NMS |
| CM55 | `ai` | 0.5 s | Feature extraction + dense network for each loaded model |
| CM55 | `app_core` | commands | Executes CM33 commands, publishes CM55 state |
| CM55 | `xip_guard` | on request | Parks the CM55 in ITCM while the CM33 writes flash |

## 3.6 Boot sequence

1. CM33 secure boots, configures TrustZone and starts the CM33 non-secure image.
2. CM33 non-secure, in `main()`: fixes P17.5 (input + pull-up) first, opens the console, clears shared memory,
   mounts the file system (formats it on a blank board — safe because the CM55 is not running yet), starts the
   sensor, network, web, MQTT, settings, time, rules, AI-link and Modbus tasks, restores the settings saved from
   the web page, arms the XIP guard and only then releases the CM55.
3. CM55 brings up the display and LVGL, the base-board I/O, radar and microphone, the AI engine and the Vision task
   (camera stays off until *Start*).
4. Saved AI models are sent from flash to the CM55 a few seconds after boot.

## 3.7 Where to read the code

Start with `proj_cm33_ns/main.c` and `proj_cm55/main.c`, then `shared/include/app_shared.h`. The
[developer guide](13-developer-guide.md) lists every directory and explains how to extend the firmware.
