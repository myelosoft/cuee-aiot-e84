<div align="center">

# AIoT PSoC™ Edge E84 by NKR ESID CUEE

**Open firmware for the TESAIoT Development Kit (Infineon PSoC™ Edge E84) — sensors, touchscreen, web dashboard,
on-device Vision on the NPU, Edge AI you train in the browser, MQTT, Modbus and no-code rules.**

[![Host tests](https://github.com/myelosoft/cuee-aiot-e84/actions/workflows/host-tests.yml/badge.svg)](https://github.com/myelosoft/cuee-aiot-e84/actions/workflows/host-tests.yml)
[![Release](https://img.shields.io/badge/release-v1.5.0-F28B3B)](CHANGELOG.md)
[![Licence](https://img.shields.io/badge/licence-Apache--2.0-blue)](LICENSE)
[![ModusToolbox](https://img.shields.io/badge/ModusToolbox-3.6-1a1a2e)](docs/en/01-getting-started.md)

**English** · [ภาษาไทย](README.th.md) · **[Website](https://myelosoft.github.io/cuee-aiot-e84/?lang=en)** · **[Live demo](https://myelosoft.github.io/cuee-aiot-e84/demo/)** · **[Docs site](https://myelosoft.github.io/cuee-aiot-e84/docs/en/)**

<img src="docs/images/social-preview.png" alt="AIoT PSoC Edge E84 by NKR ESID CUEE: open firmware for the TESAIoT Development Kit, with the LCD home page, Vision on the NPU, Edge AI Studio, MQTT, Modbus RTU, no-code rules and web dashboard" width="100%">

</div>

---

## What is this?

A firmware written from scratch — from `main()` on the CM33 application core and the CM55 (the secure-boot hand-off
is Infineon’s stock flow) — for the **TESAIoT Development Kit**
(KIT_PSE84_AI system-on-module on the QWA309 base board). It turns the kit into a complete teaching and prototyping
platform that you configure from a phone, without touching code.

- **Our own open firmware:** developed in-house by the Department of Electrical Engineering, Chulalongkorn University,
  so that every part can be studied, adapted and extended for teaching and research, beyond what earlier firmware for
  this kit allowed. Written in C and built from source with ModusToolbox, Infineon’s open libraries, FreeRTOS, lwIP,
  mbed TLS and LVGL 9.
- **Smooth:** each bus belongs to one core, so there are no cross-core locks; networking runs on the Cortex-M33,
  graphics, camera, NPU and AI on the Cortex-M55.
- **Teachable:** bilingual documentation, a PC test suite, a board simulator and a web page you can try without hardware.

### Where to start

| You are… | Go to |
|---|---|
| New to the board, no coding | [Getting started](docs/en/01-getting-started.md), then [Screen and web](docs/en/04-screen-and-web.md) |
| A student learning embedded systems or IoT | [Learning and teaching](docs/en/17-learning-and-teaching.md) — 12 labs from no-code to firmware changes |
| A teacher preparing a course | [Running a class](docs/en/17-learning-and-teaching.md#174-running-a-class) and [project ideas](docs/en/17-learning-and-teaching.md#175-project-ideas) |
| A researcher | [Research uses](docs/en/17-learning-and-teaching.md#176-research-uses) and [how to cite](#citing) |
| An experienced developer taking it further | [Advanced development](docs/en/19-advanced-development.md) — forking, invariants, budgets, porting, roadmap |
| Without a board yet | Try the [live demo in your browser](https://myelosoft.github.io/cuee-aiot-e84/demo/), or run `python3 tools/dashboard_mock_server.py` ([details](docs/en/01-getting-started.md#110-try-it-without-a-board)) |

Free for anyone — students and teachers at any institution — to use, change and teach with. Unfamiliar words:
[Glossary](docs/en/18-glossary.md).

## Features

| | Feature | Details |
|---|---|---|
| 🌡️ | **Every on-board sensor** | IMU 50 Hz, compass, pressure, temperature/humidity, 60 GHz radar, microphone, 4 pots, buttons, CapSense — [Hardware](docs/en/02-hardware.md) |
| 🖥️ | **4.3" touchscreen** | Six pages, QR codes, Thai text (Sarabun font) — [Screen and web](docs/en/04-screen-and-web.md) |
| 🌐 | **Web dashboard** | Live values and controls from any browser, works offline, 32 KB gzipped — [Screen and web](docs/en/04-screen-and-web.md) |
| 📶 | **Wi-Fi + setup network** | Scan a QR code, join from your phone, saved to flash |
| 👁️ | **Vision on the NPU** | YOLOv8n detection / YOLOv8n-cls classification, 100 % of ops on the Ethos-U55, 62 ms per frame; bring your own `.pt` with one script — [Vision](docs/en/05-vision.md) |
| 🧠 | **Edge AI Studio** | Record gestures, sounds or radar patterns, train in the browser, deploy to the board — no cloud, no Python — [Edge AI](docs/en/06-edge-ai.md) |
| ☁️ | **MQTT + TLS** | Public brokers, HiveMQ Cloud, your own EMQX/Mosquitto; remote commands; Home Assistant discovery — [MQTT](docs/en/07-mqtt.md) |
| 🏭 | **Modbus RTU / RS-485** | Read industrial sensors such as the XY-MD02 with one click; request, scan and traffic tools — [Modbus](docs/en/08-modbus.md) |
| ⚙️ | **No-code rules** | IF sensor … THEN action, 42 variables, 8 actions, running on the board — [Rules](docs/en/09-rules.md) |
| 💾 | **Saved to flash + NTP** | LittleFS with an XIP guard that parks the CM55 safely; real time from NTP — [Storage and time](docs/en/10-storage-and-time.md) |
| 🔗 | **Node-RED pack + simulator** | Two ready flows, an MQTT board simulator and a mock web server — [Node-RED and tools](docs/en/11-node-red-and-tools.md) |
| 🧩 | **Web API** | Every button is one HTTP call, most of them also over MQTT — [Web API](docs/en/12-web-api.md) |

<p align="center">
<img src="docs/images/lcd_pages.png" alt="The six LCD pages" width="49%">
<img src="docs/images/lcd_vision.png" alt="Object detection on the LCD" width="49%">
<img src="docs/images/web_ai_studio.png" alt="AI Studio on the web dashboard" width="32%">
<img src="docs/images/web_rules.png" alt="Automation rules card" width="32%">
<img src="docs/images/web_modbus.png" alt="Modbus RTU card" width="32%">
</p>

> Screenshots are rendered from this project’s own code (the web page against the mock API, the LCD with LVGL on a PC,
> detection boxes computed by the int8 model and C decoder that run on the board). Readings, timings and network names
> in them are simulated, not board measurements. The street photo is Ultralytics’ `bus.jpg` test image (AGPL-3.0),
> with faces blurred.

## Quick start

You need ModusToolbox 3.6 ([how to install](docs/en/01-getting-started.md#installing-modustoolbox-once-per-computer-3060-minutes)),
the kit connected by USB-C on the **KitProg3** port, and about 2 GB of disk space. On Windows use **modus-shell**, and
keep the project in a path without spaces.

```bash
git clone https://github.com/myelosoft/cuee-aiot-e84.git
cd cuee-aiot-e84
bash tools/setup.sh                                     # once: fetch libraries for 3 cores + apply patches
make build -j8 CUEE_WIFI_COUNTRY=WHD_COUNTRY_THAILAND   # every time
make program
```

Then **unplug the USB cable, count to ten and plug it back in** (the backlight needs a cold start). Scan the QR code on
the screen with your phone, open `http://192.168.10.1/`, and join your Wi-Fi from the **Wi-Fi** card.
Full walkthrough: [Getting started](docs/en/01-getting-started.md).

## Documentation

| Start here | Features | Reference |
|---|---|---|
| [Getting started](docs/en/01-getting-started.md) | [Vision](docs/en/05-vision.md) | [Web API](docs/en/12-web-api.md) |
| [Hardware](docs/en/02-hardware.md) | [Edge AI](docs/en/06-edge-ai.md) | [Developer guide](docs/en/13-developer-guide.md) |
| [Architecture](docs/en/03-architecture.md) | [MQTT and Home Assistant](docs/en/07-mqtt.md) | [Testing and status](docs/en/14-testing-and-status.md) |
| [Screen and web](docs/en/04-screen-and-web.md) | [Modbus RTU](docs/en/08-modbus.md) | [Troubleshooting](docs/en/15-troubleshooting.md) |
| | [Rules](docs/en/09-rules.md) · [Storage and time](docs/en/10-storage-and-time.md) | [FAQ](docs/en/16-faq.md) |
| | [Node-RED and tools](docs/en/11-node-red-and-tools.md) | [Credits](docs/CREDITS.md) |
| [Learning and teaching](docs/en/17-learning-and-teaching.md) | | [Glossary](docs/en/18-glossary.md) |
| | | [Advanced development](docs/en/19-advanced-development.md) |

All guides are also available in Thai: [docs/th](docs/th/README.md).

## Architecture at a glance

```
 CM33 secure ──► CM33 non-secure (FreeRTOS)                 CM55 (FreeRTOS)
  (boot only)     sensors · Wi-Fi · web · MQTT · NTP          LCD + touch (LVGL 9) · CapSense · RGB
                  rules · Modbus · LittleFS · AI models       radar · mic · camera + Ethos-U55 · Edge AI
                          ▲                                           ▲
                          └──── shared memory: seqlock blocks + two command rings ────┘
```

Details: [Architecture](docs/en/03-architecture.md).

## Status

| | Board-confirmed | PC-tested only |
|---|---|---|
| Build/flash, LCD + touch, all sensors, Vision (62 ms/frame), web dashboard, Wi-Fi | ✅ | |
| MQTT/TLS/Home Assistant, flash storage + XIP guard, NTP, rules, Thai font, Edge AI, Modbus | | ✅ waiting for board runs |

Known issues: the camera image still shows some horizontal colour streaks (detection still works); see
[Testing and status](docs/en/14-testing-and-status.md) and its [known limitations](docs/en/14-testing-and-status.md#146-known-limitations). Board test reports are
very welcome.

## Roadmap

- [x] v1.0–1.1 — sensors, LCD, web dashboard, Wi-Fi + SoftAP, Vision on the NPU
- [x] v1.2 — MQTT, TLS, remote commands, Home Assistant
- [x] v1.3 — flash storage + XIP guard, NTP, rules, Thai font, Node-RED pack
- [x] v1.4 — Edge AI Studio, IMU 50 Hz, gzip web page
- [x] v1.5 — Modbus RTU over RS-485
- [ ] Bluetooth LE — Web Bluetooth dashboard and Wi-Fi provisioning
- [ ] Firmware update from the web page (OTA)
- [ ] OPTIGA™ Trust M on mikroBUS for TLS keys
- [ ] USB HID: keyboard, mouse, barcode scanner
- [ ] Arduino-style header and external I2C sensors (e.g. BME280)

## Contributing

Issues, board test reports and pull requests are welcome — see [CONTRIBUTING.md](CONTRIBUTING.md) and
[SECURITY.md](SECURITY.md). Fixes that belong in Infineon or TESAIoT code are tracked in
[docs/upstream](docs/upstream/README.md).

## Citing

If this firmware helps your course, project, thesis or paper, please cite it — GitHub’s **Cite this repository**
button uses [CITATION.cff](CITATION.cff):

> N. Kasamsumran, *AIoT PSoC Edge E84 by NKR ESID CUEE* (version 1.5.0), Embedded Systems and IC Design (ESID) Research Laboratory,
> Department of Electrical Engineering, Faculty of Engineering, Chulalongkorn University, 2026.
> https://github.com/myelosoft/cuee-aiot-e84

## Licence

- Application code, web page, tools and documentation: **Apache-2.0** ([LICENSE](LICENSE), [NOTICE](NOTICE)).
- Third-party parts keep their own licences — BSP and patches from the TESAIoT SDK (Apache-2.0), Infineon material
  (Infineon licence/EULA), LittleFS (BSD-3), Bosch BMI270 data (BSD-3), Sarabun font (OFL 1.1). See [docs/CREDITS.md](docs/CREDITS.md).
- **The bundled YOLOv8n models (`proj_cm55/vision/models/model_*.c`) are AGPL-3.0** (Ultralytics). Distributing a
  firmware image that contains them brings AGPL-3.0 obligations — see [Vision → Model licence](docs/en/05-vision.md#56-model-licence).

## Credits

Engineered by **Dr. Natthakorn Kasamsumran (NKR)**, Embedded Systems and IC Design (ESID) Research Laboratory, Department of Electrical Engineering,
Faculty of Engineering, Chulalongkorn University.

### Acknowledgements

- **Asst. Prof. Dr. Suree Pumrin (SPR)**, Embedded Systems and IC Design (ESID) Research Laboratory, who together with the author received the
  TESAIoT Development Kits from TESA.
- The TESAIoT programme of the Thai Embedded Systems Association (TESA), for the board support package, patches and
  board knowledge.
- Infineon Technologies, for ModusToolbox and its code examples.

“PSoC” and “OPTIGA” are trademarks of Infineon Technologies AG. This project is not affiliated with or endorsed by
Infineon or TESA.
