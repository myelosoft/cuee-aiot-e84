# Documentation — AIoT PSoC™ Edge E84 by NKR ESID CUEE

[ภาษาไทย](../th/README.md) · [Back to the project README](../../README.md)

Read the guides in order the first time; after that, jump to what you need. New to embedded systems? Start with
[Learning and teaching](17-learning-and-teaching.md) and keep the [Glossary](18-glossary.md) open.

| # | Guide | What it covers |
|---|---|---|
| 1 | [Getting started](01-getting-started.md) | Tools, build, flash, first boot, Wi-Fi setup, updating, build options |
| 2 | [Hardware](02-hardware.md) | The kit, every sensor and device, switches, shared pins, safety notes |
| 3 | [Architecture](03-architecture.md) | Three cores, shared memory, bus ownership, task list, boot sequence |
| 4 | [Screen and web dashboard](04-screen-and-web.md) | The six LCD pages, every web card, Wi-Fi and SoftAP, serial console |
| 5 | [Vision (camera + NPU)](05-vision.md) | Classification and detection, accuracy and timing, bringing your own YOLO model |
| 6 | [Edge AI (AI Studio)](06-edge-ai.md) | Record, train and deploy gesture, sound and radar models from the browser |
| 7 | [MQTT and Home Assistant](07-mqtt.md) | Brokers, TLS, topics, telemetry JSON, remote commands, Home Assistant |
| 8 | [Modbus RTU over RS-485](08-modbus.md) | Wiring an XY-MD02, points, request/scan/traffic tools, safety |
| 9 | [Automation rules](09-rules.md) | IF … THEN … rules on the board, variables, actions, the rule text format |
| 10 | [Storage and time](10-storage-and-time.md) | What is saved to flash, the XIP guard, NTP clock and time zones |
| 11 | [Node-RED and PC tools](11-node-red-and-tools.md) | Flow pack, board simulator, mock server, release script |
| 12 | [Web API reference](12-web-api.md) | Every HTTP endpoint, parameters, and which ones work over MQTT |
| 13 | [Developer guide](13-developer-guide.md) | Project layout, adding sensors/endpoints/rules, editing the web page, coding rules |
| 14 | [Testing and status](14-testing-and-status.md) | What is proven on the board, what is proven on a PC, what to check next |
| 15 | [Troubleshooting](15-troubleshooting.md) | Symptoms and fixes, by area |
| 16 | [FAQ](16-faq.md) | Short answers to common questions |
| 17 | [Learning and teaching](17-learning-and-teaching.md) | Where to start, 12 labs, running a class, project ideas, research uses, citing |
| 18 | [Glossary](18-glossary.md) | Plain explanations of the technical words |
| 19 | [Advanced development](19-advanced-development.md) | Forking, invariants, memory budgets, debugging, upgrades, porting, roadmap starting points, product hardening |

Other documents:

- [Credits and licences](../CREDITS.md) — what came from where, and under which licence
- [Upstream contribution notes](../upstream/README.md) — bugs and improvements worth sending to Infineon and TESAIoT
- [Changelog](../../CHANGELOG.md) · [Contributing](../../CONTRIBUTING.md) · [Security policy](../../SECURITY.md)

## Conventions used in these guides

- `<base>` is the board’s MQTT base topic, e.g. `cuee/e84-d3e4f5`.
- `192.168.1.57` stands for your board’s IP address; it is shown on the LCD and in the serial log.
- Commands are written for a bash shell. On Windows use **modus-shell**, where drive `C:` is `/cygdrive/c`.
- “Board-confirmed” means tested on real hardware; “PC-tested” means tested with the host test suite, mocks or simulators but not yet on a board. See [Testing and status](14-testing-and-status.md).
