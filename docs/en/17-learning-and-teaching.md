# 17. Learning and teaching

[Docs index](README.md) · [ภาษาไทย](../th/17-learning-and-teaching.md)

This firmware is free for anyone to use, study, change and teach with: students and teachers at Chulalongkorn
University or any other school, university or company, for coursework, projects, theses and research. The
[licence](#178-using-it-at-your-institution) asks only that you keep the copyright and licence notices.

## 17.1 Where to start

| You are… | Start with | Then |
|---|---|---|
| **New to the board, no coding** | [Getting started](01-getting-started.md) → [Screen and web](04-screen-and-web.md) | Labs 1–6 below, [Rules](09-rules.md), [Edge AI](06-edge-ai.md) |
| **Learning embedded C / IoT** | Labs 1–4, then [Architecture](03-architecture.md) | Labs 9–12, [Developer guide](13-developer-guide.md) |
| **Teaching a course** | [17.3 Labs](#173-lab-sequence) and [17.4 Running a class](#174-running-a-class) | [17.5 Project ideas](#175-project-ideas) |
| **Doing research** | [17.6 Research uses](#176-research-uses) | [Vision](05-vision.md), [Edge AI](06-edge-ai.md), [Testing and status](14-testing-and-status.md) |
| **Without a board** | [Try it without a board](01-getting-started.md#110-try-it-without-a-board) | Board simulator, host tests (Lab 12) |

New words are explained in the [Glossary](18-glossary.md).

## 17.2 What each part teaches

| Topic | Where to see it | Where to read the code |
|---|---|---|
| Sensors and units (I2C, I3C, SPI, ADC) | Dashboard cards, LCD pages | `proj_cm33_ns/drivers/`, `proj_cm55/io/`, `proj_cm55/radar/` |
| Real-time operating system (tasks, queues, priorities) | `[HB]` line on the serial console | `proj_cm33_ns/main.c`, [Architecture 3.5](03-architecture.md#35-main-tasks) |
| Two cores working together (shared memory, seqlock) | Everything on the LCD comes from the other core | `shared/include/app_shared.h`, [Architecture 3.4](03-architecture.md#34-shared-memory) |
| Networking (Wi-Fi, HTTP server, JSON API) | Web dashboard, `curl` | `proj_cm33_ns/services/web_server.c`, `api.c` |
| IoT messaging (MQTT, TLS, Home Assistant) | MQTT card, MQTTX, Node-RED | `proj_cm33_ns/services/mqtt_client.c`, [MQTT](07-mqtt.md) |
| Industrial buses (Modbus RTU, RS-485, CRC) | Modbus card, traffic view | `proj_cm33_ns/services/modbus.c`, [Modbus](08-modbus.md) |
| Event-driven automation | Rules card | `proj_cm33_ns/services/rules.c`, [Rules](09-rules.md) |
| Flash storage and file systems | Time & storage card | `proj_cm33_ns/services/storage.c`, [Storage and time](10-storage-and-time.md) |
| Graphical user interfaces (LVGL) | The touchscreen | `proj_cm55/app/ui.c` |
| Machine learning on a microcontroller (TinyML) | AI Studio | `proj_cm33_ns/web/ai_core.js`, `proj_cm55/ai/`, [Edge AI](06-edge-ai.md) |
| Neural-network accelerators (NPU, int8 quantisation) | Vision card, NPU time | `proj_cm55/vision/`, `tools/vision/pt2fw.py`, [Vision](05-vision.md) |
| Software testing without hardware | `bash tests/host/run.sh` | `tests/host/`, [Developer guide 13.9](13-developer-guide.md#139-tests) |

## 17.3 Lab sequence

Twelve labs, from no code to changing the firmware. Each takes one lab session (about 2–3 hours) unless noted.
Labs 1–8 need only the dashboard; labs 9–12 need a computer with ModusToolbox (labs 9 and 12 also work without a
board).

| # | Lab | Students will… | Needs | Read |
|---|---|---|---|---|
| 1 | **Meet the board** | Boot the board, join Wi-Fi with a phone, find every sensor on the dashboard, read the `[HB]` line | Board, phone | [Getting started](01-getting-started.md), [Screen and web](04-screen-and-web.md) |
| 2 | **Sensors and units** | Tilt and turn the board, calibrate the compass, compare pressure/altitude with a phone, measure sound in dBFS; explain each unit | Board | [Hardware](02-hardware.md) |
| 3 | **No-code automation** | Build rules: hot > 30 °C → LED + message; someone there (radar) → LCD page; a rule with *hold* and *cool-down*; explain why those two fields exist | Board | [Rules](09-rules.md) |
| 4 | **IoT with MQTT** | Connect to a broker, watch telemetry in MQTTX, send a command, read the JSON, decide which topic carries what | Board, PC, internet | [MQTT](07-mqtt.md) |
| 5 | **Dashboards with Node-RED** | Import the flow pack, build a 1-hour chart, log to CSV, send a Thai message to the LCD | Lab 4, Node-RED | [Node-RED and tools](11-node-red-and-tools.md) |
| 6 | **Teach the board (Edge AI)** | Record 3 gestures, train, read the confusion matrix, retrain with too few samples and explain what changes, deploy, use the result in a rule | Board, a browser | [Edge AI](06-edge-ai.md) |
| 7 | **Vision on the NPU** | Detect and classify objects, change the threshold, note NPU time and fps, discuss int8 and why the NPU is faster | Board with camera | [Vision](05-vision.md) |
| 8 | **Industrial sensor (Modbus RTU)** | Wire an XY-MD02, read it with one click, then build the same request by hand in the *request* tool and check the CRC | Board, XY-MD02 or other RS-485 sensor, 5–30 V supply | [Modbus](08-modbus.md) |
| 9 | **Scripting the board** | Use `curl` and Python with the Web API: log a sensor to CSV for 10 minutes and plot it | PC (board or mock server) | [Web API](12-web-api.md) |
| 10 | **First firmware change** | Build and flash, change a text on the LCD, then add a rule variable | ModusToolbox, board | [Developer guide 13.4](13-developer-guide.md#134-adding-a-rule-variable-or-action) |
| 11 | **Add an API endpoint** | Add `/api/hello` that returns JSON, call it from the browser and over MQTT, explain why some endpoints refuse MQTT | ModusToolbox, board | [Developer guide 13.6](13-developer-guide.md#136-adding-an-api-endpoint), [Web API 12.3](12-web-api.md#123-who-may-call-what) |
| 12 | **Testing without hardware** | Run the host tests, break something on purpose, watch a test fail, write one new test | PC with gcc (Linux, macOS or WSL) | [Developer guide 13.9](13-developer-guide.md#139-tests) |

Ideas for what to hand in: screenshots with the readings explained, the rule text or flow you built, a short CSV
and plot, the confusion matrix with a paragraph on what it shows, a commit or patch for labs 10–12.

## 17.4 Running a class

- **Prepare the boards once.** Build on the teacher’s computer and flash every board with `make program`; students
  then need only a phone or a browser for labs 1–8. Share the source with students, not the `.hex` file
  ([why](../CREDITS.md#binary-releases)).
- **Telling boards apart.** Each board’s setup network (`CUEE-E84-xxxx`), MQTT topic and client ID contain part of its
  MAC address. Put a sticker with those four characters on each board.
- **One network for the room.** A dedicated router or phone hotspot avoids university Wi-Fi that blocks devices.
  Boards see channels 12–13 only when built with `CUEE_WIFI_COUNTRY=WHD_COUNTRY_THAILAND`.
- **A local broker** (Mosquitto or EMQX on the teacher’s PC) is faster and more reliable than a public broker when
  thirty boards publish at once ([MQTT brokers](07-mqtt.md#72-brokers)).
- **Between groups,** press *Reset settings* on the Time & storage card: Wi-Fi, MQTT, rules, Modbus points and AI
  models go back to the defaults ([Storage and time](10-storage-and-time.md#101-what-is-saved-to-flash)).
- **The setup network password** is `cuee1234` on every board. Change `WIFI_AP_PASSWORD` in
  `proj_cm33_ns/app_config.h` before building if students should not reach each other’s boards.
- **More students than boards?** Pair the [online demo](https://myelosoft.github.io/cuee-aiot-e84/demo/), the mock server and the board simulator with the
  real boards: everyone can do
  labs 3, 4, 5, 6 (training part) and 9 on a laptop.
- **Safety:** read the [switches](02-hardware.md#23-switches) and
  [shared pins](02-hardware.md#24-shared-pins--read-this-before-wiring-anything) before anyone wires anything to the
  board. The web page has no login: keep boards on a lab network ([SECURITY.md](../../SECURITY.md)).

## 17.5 Project ideas

| Level | Project | Uses |
|---|---|---|
| Starter | Classroom comfort monitor: temperature, humidity and noise with alerts on the LCD | Sensors, rules, Thai messages |
| Starter | “Is anyone here?” room sign using the radar, with a daily count in Node-RED | Radar, MQTT, Node-RED |
| Starter | Gesture remote control: wave or shake to change the RGB matrix or LCD page | Edge AI, rules |
| Intermediate | Lab environment logger with an industrial Modbus sensor, a CSV log and a weekly report | Modbus, MQTT, Node-RED |
| Intermediate | Library noise meter that learns “quiet / talking / alarm” sounds | Edge AI (sound), rules, MQTT |
| Intermediate | Smart-home node for Home Assistant: sensors, presence and a camera person count | MQTT discovery, Vision |
| Intermediate | Energy or soil sensor over RS-485 with thresholds and alerts | Modbus, rules, MQTT |
| Advanced | Train a YOLO model for your own objects (e.g. lab tools) and measure accuracy and NPU time | `pt2fw.py`, Vision |
| Advanced | Compare on-device models: size, latency and accuracy for motion, sound and radar | AI Studio, `cuee_ai.py` |
| Advanced | Add a new sensor or peripheral and send it upstream as a pull request | [Developer guide](13-developer-guide.md) |
| Advanced | Items from the [roadmap](../../README.md#roadmap): BLE provisioning, OTA updates, OPTIGA Trust M, USB HID | Firmware development |

## 17.6 Research uses

- **TinyML and NPUs:** `pt2fw.py` reports NPU coverage, size, arena and estimated time for any YOLO model; the board
  reports measured NPU time. Good for latency/accuracy/size trade-off studies.
- **On-device learning workflows:** AI Studio trains in the browser and deploys in seconds; datasets export as JSON
  and `cuee_ai.py` reproduces training in Python ([Edge AI 6.5](06-edge-ai.md#65-going-further-in-python)).
- **Sensor data collection:** raw radar chirps and microphone frames are available to your own code
  ([Developer guide 13.8](13-developer-guide.md#138-raw-sensor-data-for-your-own-ml)); telemetry can be logged over MQTT.
- **Embedded systems design:** a documented dual-core design with one owner per bus, a seqlock protocol and an XIP
  guard for flash writes ([Architecture](03-architecture.md), [Storage and time](10-storage-and-time.md)).
- **Industrial IoT:** a Modbus RTU master with traffic logging and MQTT bridging ([Modbus](08-modbus.md)).

For reproducible results, state the release tag (e.g. `v1.5.0`) or commit, the build options and the ModusToolbox
version, and mark which numbers were measured on a board ([Testing and status](14-testing-and-status.md)).

### Citing this work

GitHub shows a **Cite this repository** button built from [`CITATION.cff`](../../CITATION.cff). In text:

> N. Kasamsumran, *AIoT PSoC Edge E84 by NKR ESID CUEE* (version 1.5.0), Embedded Systems and IC Design (ESID)
> Research Laboratory, Department of Electrical Engineering, Faculty of Engineering, Chulalongkorn University, 2026.
> https://github.com/myelosoft/cuee-aiot-e84

## 17.7 Sharing back

Lab sheets, translations, board test reports, bug fixes and new features help every school that uses the kit.
See [CONTRIBUTING.md](../../CONTRIBUTING.md); a short issue saying “we used it in course X” is welcome too.

## 17.8 Using it at your institution

- The application code, web page, tools and documentation are **Apache-2.0**: you may use, copy, change and
  redistribute them, including in courses, theses and commercial work. Keep `LICENSE` and `NOTICE` with any copy, and
  say what you changed.
- Third-party parts keep their own licences ([CREDITS](../CREDITS.md)). The bundled YOLOv8 models are **AGPL-3.0**
  ([Vision 5.6](05-vision.md#56-model-licence)), and a built `.hex` contains Infineon libraries
  ([Binary releases](../CREDITS.md#binary-releases)).
- A credit such as “based on AIoT PSoC Edge E84 by NKR ESID CUEE, Chulalongkorn University” is appreciated in
  slides, reports and papers.
