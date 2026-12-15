# 16. FAQ

[Docs index](README.md) · [ภาษาไทย](../th/16-faq.md)

**I have never programmed a microcontroller. Can I use this?**
Yes. Once the board is flashed, everything — Wi-Fi, MQTT, rules, Modbus, AI training — is set up from a phone or a
browser. Start with [Getting started](01-getting-started.md) and the first labs in
[Learning and teaching](17-learning-and-teaching.md#173-lab-sequence). C is needed only to change the firmware itself.

**Can I use it in my course, project or thesis at another university?**
Yes, anyone may use, change and teach with it under Apache-2.0; keep `LICENSE` and `NOTICE`. A credit or citation is
appreciated ([how to cite](17-learning-and-teaching.md#citing-this-work)).

**Where do I get the kit?**
The TESAIoT Development Kit comes through the TESAIoT programme of the Thai Embedded Systems Association (TESA); ask
TESA about availability. Without a kit you can still use the [mock server and simulator](01-getting-started.md#110-try-it-without-a-board).

**I have 30 students and 10 boards. How do I run labs?**
See [Running a class](17-learning-and-teaching.md#174-running-a-class): flash all boards from one computer, use a local
broker, and let students without a board use the simulators.

**Can I give students the `.hex` file instead of the source?**
Flash the boards yourself and share the source instead; the built image contains Infineon libraries with their own
terms ([Binary releases](../CREDITS.md#binary-releases)).

**Is this the official TESAIoT firmware?**
No. It is a separate open firmware developed in-house by the Embedded Systems and IC Design (ESID) Research
Laboratory, Department of Electrical Engineering, Faculty of Engineering, Chulalongkorn University, for the same
TESAIoT Development Kit. The aim is a firmware the department can fully study and extend for teaching and research.
It builds on the TESAIoT board support package, some of its patches and its board knowledge, with thanks (see
[CREDITS](../CREDITS.md)); the application code on every core is its own.

**Can I switch back to the TESAIoT firmware?**
Yes. Flash it as usual. The file system volume uses the same location and format, so neither firmware overwrites the
other’s code and saved files stay.

**Does it work with other PSoC Edge kits (KIT_PSE84_EVAL, KIT_PSE84_AI without the base board)?**
Not as is. The BSP and drivers target the KIT_PSE84_AI SoM on the QWA309 base board. The CM33 services, the web
page, MQTT, rules and the Edge AI engine are portable; the pin map, display and base-board drivers would need work.

**Do I need internet?**
No, except for MQTT to a cloud broker and NTP. The web page, AI Studio, rules and Vision all work offline, even on
the board’s own setup network.

**Do I need Python?**
No for normal use. Python is optional: converting your own YOLO model (`pt2fw.py`), training AI models outside the
browser (`cuee_ai.py`), the simulators and the tests.

**Where is my AI dataset stored?**
In your browser (IndexedDB). The board stores only the trained model. Use *Export dataset* to keep a copy.

**How many boards can share one public MQTT broker?**
As many as you like: each board’s topic contains part of its MAC. For a classroom, a local EMQX or Mosquitto is more
reliable than a public broker.

**Is it secure enough for a product?**
No — it is designed for teaching and lab use: no login or HTTPS on the web page, passwords stored unencrypted on flash,
public brokers by default. See [SECURITY.md](../../SECURITY.md).

**Why is there no OTA, BLE or USB?**
They are on the [roadmap](../../README.md#roadmap). OTA and BLE are next.

**Can I use the YOLO models commercially?**
The shipped YOLOv8n weights are AGPL-3.0. Read [Vision → Model licence](05-vision.md#56-model-licence).

**How do I contribute?**
Read [CONTRIBUTING.md](../../CONTRIBUTING.md). Board test reports are the most valuable contribution right now.
