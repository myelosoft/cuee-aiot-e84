<div align="center">

# AIoT PSoC™ Edge E84 by NKR ESID CUEE

**เฟิร์มแวร์เปิดสำหรับ TESAIoT Development Kit (Infineon PSoC™ Edge E84) — เซนเซอร์ จอสัมผัส เว็บแดชบอร์ด
Vision บน NPU, Edge AI ที่เทรนในเบราว์เซอร์, MQTT, Modbus และกฎอัตโนมัติแบบไม่ต้องเขียนโค้ด**

[![Host tests](https://github.com/myelosoft/cuee-aiot-e84/actions/workflows/host-tests.yml/badge.svg)](https://github.com/myelosoft/cuee-aiot-e84/actions/workflows/host-tests.yml)
[![Release](https://img.shields.io/badge/release-v1.5.0-F28B3B)](CHANGELOG.md)
[![Licence](https://img.shields.io/badge/licence-Apache--2.0-blue)](LICENSE)
[![ModusToolbox](https://img.shields.io/badge/ModusToolbox-3.6-1a1a2e)](docs/th/01-getting-started.md)

[English](README.md) · **ภาษาไทย** · **[เว็บไซต์](https://myelosoft.github.io/cuee-aiot-e84/?lang=th)** · **[ลองเดโม](https://myelosoft.github.io/cuee-aiot-e84/demo/)** · **[เว็บเอกสาร](https://myelosoft.github.io/cuee-aiot-e84/docs/th/)**

<img src="docs/images/social-preview.png" alt="AIoT PSoC Edge E84 by NKR ESID CUEE: เฟิร์มแวร์เปิดสำหรับ TESAIoT Development Kit พร้อมหน้าจอ LCD, Vision บน NPU, Edge AI Studio, MQTT, Modbus RTU, กฎอัตโนมัติ และเว็บแดชบอร์ด" width="100%">

</div>

---

## นี่คืออะไร

เฟิร์มแวร์ที่เขียนใหม่ตั้งแต่ `main()` ของคอร์ CM33 ฝั่งแอปพลิเคชันและ CM55 (ส่วน secure boot ใช้ขั้นตอนมาตรฐานของ Infineon) สำหรับ **TESAIoT Development Kit** (SoM KIT_PSE84_AI บนบอร์ดฐาน QWA309)
ทำให้บอร์ดกลายเป็นแพลตฟอร์มสำหรับสอนและทำต้นแบบที่ตั้งค่าได้จากมือถือ โดยไม่ต้องแตะโค้ด

- **เฟิร์มแวร์เปิดที่พัฒนาเอง:** พัฒนาขึ้นเองในนามภาควิชาวิศวกรรมไฟฟ้า จุฬาลงกรณ์มหาวิทยาลัย เพื่อให้ศึกษา ปรับแก้
  และต่อยอดได้ทุกส่วนทั้งในการสอนและงานวิจัย ก้าวข้ามข้อจำกัดของเฟิร์มแวร์รุ่นก่อน ๆ ของบอร์ดนี้ เขียนด้วย C และ build
  จากซอร์สด้วย ModusToolbox, ไลบรารีเปิดของ Infineon, FreeRTOS, lwIP, mbed TLS และ LVGL 9
- **ลื่น:** แต่ละบัสมีเจ้าของคอร์เดียว จึงไม่ต้องมี lock ข้ามคอร์ — งานเครือข่ายอยู่บน Cortex-M33 ส่วนกราฟิก กล้อง NPU และ AI อยู่บน Cortex-M55
- **สอนได้:** เอกสารสองภาษา ชุดทดสอบบน PC ตัวจำลองบอร์ด และหน้าเว็บที่ลองได้โดยไม่มีบอร์ด

### เริ่มตรงไหนดี

| คุณคือ… | ไปที่ |
|---|---|
| เพิ่งเริ่มใช้บอร์ด ยังไม่เขียนโค้ด | [เริ่มต้นใช้งาน](docs/th/01-getting-started.md) แล้วต่อด้วย [หน้าจอและเว็บ](docs/th/04-screen-and-web.md) |
| นิสิตนักศึกษาที่เรียนระบบฝังตัวหรือ IoT | [การเรียนและการสอน](docs/th/17-learning-and-teaching.md) — 12 แล็บ ตั้งแต่ไม่เขียนโค้ดจนถึงแก้เฟิร์มแวร์ |
| อาจารย์ที่เตรียมรายวิชา | [การจัดการเรียนการสอนในชั้น](docs/th/17-learning-and-teaching.md#174-การจัดการเรียนการสอนในชั้น) และ [ไอเดียโครงงาน](docs/th/17-learning-and-teaching.md#175-ไอเดียโครงงาน) |
| นักวิจัย | [การใช้ในงานวิจัย](docs/th/17-learning-and-teaching.md#176-การใช้ในงานวิจัย) และ [การอ้างอิง](#การอ้างอิง) |
| นักพัฒนาสายแข็งที่จะต่อยอดเอง | [การพัฒนาขั้นสูง](docs/th/19-advanced-development.md) — fork, กติกาที่ห้ามละเมิด, งบหน่วยความจำ, port, roadmap |
| ยังไม่มีบอร์ด | ลอง[เดโมในเบราว์เซอร์](https://myelosoft.github.io/cuee-aiot-e84/demo/) หรือรัน `python3 tools/dashboard_mock_server.py` ([รายละเอียด](docs/th/01-getting-started.md#110-ลองโดยไม่มีบอร์ด)) |

ใช้ แก้ไข และนำไปสอนได้ฟรี ทั้งนิสิต นักศึกษา และอาจารย์ทุกสถาบัน คำศัพท์ที่ไม่คุ้นดูได้ที่ [อภิธานศัพท์](docs/th/18-glossary.md)

## ความสามารถ

| | ฟีเจอร์ | รายละเอียด |
|---|---|---|
| 🌡️ | **เซนเซอร์ทุกตัวบนบอร์ด** | IMU 50 Hz, เข็มทิศ, ความดัน, อุณหภูมิ/ความชื้น, เรดาร์ 60 GHz, ไมโครโฟน, ลูกบิด 4 ตัว, ปุ่ม, CapSense — [ฮาร์ดแวร์](docs/th/02-hardware.md) |
| 🖥️ | **จอสัมผัส 4.3"** | หกหน้า, QR code, ข้อความภาษาไทย (ฟอนต์ Sarabun) — [หน้าจอและเว็บ](docs/th/04-screen-and-web.md) |
| 🌐 | **เว็บแดชบอร์ด** | ค่าสดและปุ่มควบคุมจากเบราว์เซอร์ใดก็ได้ ใช้ได้แบบออฟไลน์ 32 KB (gzip) — [หน้าจอและเว็บ](docs/th/04-screen-and-web.md) |
| 📶 | **Wi-Fi + เครือข่าย setup** | สแกน QR แล้วต่อ Wi-Fi จากมือถือ บันทึกลง flash |
| 👁️ | **Vision บน NPU** | YOLOv8n detection / YOLOv8n-cls classification, op 100 % บน Ethos-U55, 62 ms ต่อภาพ; แปลง `.pt` ของตัวเองด้วยสคริปต์เดียว — [Vision](docs/th/05-vision.md) |
| 🧠 | **Edge AI Studio** | อัดท่าทาง เสียง หรือรูปแบบเรดาร์ เทรนในเบราว์เซอร์ แล้ว deploy ลงบอร์ด — ไม่ต้องใช้คลาวด์หรือ Python — [Edge AI](docs/th/06-edge-ai.md) |
| ☁️ | **MQTT + TLS** | broker สาธารณะ, HiveMQ Cloud, EMQX/Mosquitto ของตัวเอง; สั่งงานระยะไกล; Home Assistant discovery — [MQTT](docs/th/07-mqtt.md) |
| 🏭 | **Modbus RTU / RS-485** | อ่านเซนเซอร์อุตสาหกรรมเช่น XY-MD02 ด้วยปุ่มเดียว; เครื่องมือ request, scan, traffic — [Modbus](docs/th/08-modbus.md) |
| ⚙️ | **กฎแบบไม่ต้องเขียนโค้ด** | IF เซนเซอร์ … THEN ทำ …, 42 ตัวแปร, 8 การกระทำ, รันบนบอร์ด — [กฎ](docs/th/09-rules.md) |
| 💾 | **จำค่าลง flash + NTP** | LittleFS พร้อม XIP guard ที่จอด CM55 อย่างปลอดภัย; เวลาจริงจาก NTP — [การจำค่าและเวลา](docs/th/10-storage-and-time.md) |
| 🔗 | **Node-RED pack + ตัวจำลอง** | flow สำเร็จรูป 2 ชุด, บอร์ดจำลองบน MQTT และ mock เว็บเซิร์ฟเวอร์ — [Node-RED และเครื่องมือ](docs/th/11-node-red-and-tools.md) |
| 🧩 | **Web API** | ทุกปุ่มคือคำขอ HTTP หนึ่งครั้ง ส่วนใหญ่สั่งผ่าน MQTT ได้ด้วย — [Web API](docs/th/12-web-api.md) |

<p align="center">
<img src="docs/images/lcd_pages.png" alt="หกหน้าบนจอ LCD" width="49%">
<img src="docs/images/lcd_vision.png" alt="object detection บนจอ LCD" width="49%">
<img src="docs/images/web_ai_studio.png" alt="AI Studio บนเว็บแดชบอร์ด" width="32%">
<img src="docs/images/web_rules.png" alt="การ์ดกฎอัตโนมัติ" width="32%">
<img src="docs/images/web_modbus.png" alt="การ์ด Modbus RTU" width="32%">
</p>

> ภาพทั้งหมดเรนเดอร์จากโค้ดจริงของโปรเจกต์นี้ (หน้าเว็บรันกับ mock API, จอ LCD เรนเดอร์ด้วย LVGL บน PC,
> กรอบตรวจจับคำนวณด้วยโมเดล int8 และโค้ด decode ภาษา C ตัวเดียวกับที่รันบนบอร์ด) ค่าที่อ่านได้ เวลาประมวลผล
> และชื่อเครือข่ายในภาพเป็นค่าจำลอง ไม่ใช่ค่าที่วัดจากบอร์ด ภาพถนนคือภาพทดสอบ `bus.jpg` ของ Ultralytics (AGPL-3.0)
> และเบลอใบหน้าแล้ว

## เริ่มใช้งานอย่างเร็ว

ต้องมี ModusToolbox 3.6 ([วิธีติดตั้ง](docs/th/01-getting-started.md#ติดตั้ง-modustoolbox-ครั้งเดียวต่อเครื่อง-3060-นาที)), บอร์ดเสียบ USB-C ช่อง **KitProg3**
และพื้นที่ว่างราว 2 GB บน Windows ใช้ **modus-shell** และเก็บโปรเจกต์ใน path ที่ไม่มีช่องว่าง

```bash
git clone https://github.com/myelosoft/cuee-aiot-e84.git
cd cuee-aiot-e84
bash tools/setup.sh                                     # ครั้งเดียว: ดึงไลบรารีสามคอร์ + ใส่ patch
make build -j8 CUEE_WIFI_COUNTRY=WHD_COUNTRY_THAILAND   # ทุกครั้ง
make program
```

แล้ว **ถอดสาย USB นับ 10 แล้วเสียบใหม่** (backlight ต้องการ cold start) สแกน QR บนจอด้วยมือถือ เปิด `http://192.168.10.1/`
แล้วต่อ Wi-Fi จากการ์ด **Wi-Fi** — ขั้นตอนเต็ม: [เริ่มต้นใช้งาน](docs/th/01-getting-started.md)

## เอกสาร

| เริ่มที่นี่ | ฟีเจอร์ | อ้างอิง |
|---|---|---|
| [เริ่มต้นใช้งาน](docs/th/01-getting-started.md) | [Vision](docs/th/05-vision.md) | [Web API](docs/th/12-web-api.md) |
| [ฮาร์ดแวร์](docs/th/02-hardware.md) | [Edge AI](docs/th/06-edge-ai.md) | [คู่มือนักพัฒนา](docs/th/13-developer-guide.md) |
| [สถาปัตยกรรม](docs/th/03-architecture.md) | [MQTT และ Home Assistant](docs/th/07-mqtt.md) | [การทดสอบและสถานะ](docs/th/14-testing-and-status.md) |
| [หน้าจอและเว็บ](docs/th/04-screen-and-web.md) | [Modbus RTU](docs/th/08-modbus.md) | [แก้ปัญหา](docs/th/15-troubleshooting.md) |
| | [กฎ](docs/th/09-rules.md) · [การจำค่าและเวลา](docs/th/10-storage-and-time.md) | [คำถามที่พบบ่อย](docs/th/16-faq.md) |
| | [Node-RED และเครื่องมือ](docs/th/11-node-red-and-tools.md) | [เครดิต](docs/CREDITS.md) |
| [การเรียนและการสอน](docs/th/17-learning-and-teaching.md) | | [อภิธานศัพท์](docs/th/18-glossary.md) |
| | | [การพัฒนาขั้นสูง](docs/th/19-advanced-development.md) |

เอกสารภาษาอังกฤษทุกหัวข้ออยู่ที่ [docs/en](docs/en/README.md)

## สถาปัตยกรรมโดยย่อ

```
 CM33 secure ──► CM33 non-secure (FreeRTOS)                 CM55 (FreeRTOS)
  (boot only)     เซนเซอร์ · Wi-Fi · เว็บ · MQTT · NTP          จอ + ทัช (LVGL 9) · CapSense · RGB
                  กฎ · Modbus · LittleFS · โมเดล AI             เรดาร์ · ไมค์ · กล้อง + Ethos-U55 · Edge AI
                          ▲                                           ▲
                          └──── หน่วยความจำร่วม: seqlock ต่อบล็อก + คิวคำสั่ง 2 ทิศ ────┘
```

รายละเอียด: [สถาปัตยกรรม](docs/th/03-architecture.md)

## สถานะ

| | ยืนยันบนบอร์ดแล้ว | ทดสอบบน PC เท่านั้น |
|---|---|---|
| build/flash, จอ + ทัช, เซนเซอร์ทุกตัว, Vision (62 ms/ภาพ), เว็บแดชบอร์ด, Wi-Fi | ✅ | |
| MQTT/TLS/Home Assistant, flash + XIP guard, NTP, กฎ, ฟอนต์ไทย, Edge AI, Modbus | | ✅ รอทดสอบบนบอร์ด |

ปัญหาที่รู้อยู่: ภาพกล้องยังมีเส้นสีแนวนอนบางบรรทัด (detection ยังใช้ได้) ดู[การทดสอบและสถานะ](docs/th/14-testing-and-status.md)
และ[ข้อจำกัดที่รู้อยู่](docs/th/14-testing-and-status.md#146-ข้อจำกัดที่รู้อยู่) — ยินดีรับรายงานผลจากบอร์ดจริงมาก

## Roadmap

- [x] v1.0–1.1 — เซนเซอร์, จอ LCD, เว็บแดชบอร์ด, Wi-Fi + SoftAP, Vision บน NPU
- [x] v1.2 — MQTT, TLS, สั่งงานระยะไกล, Home Assistant
- [x] v1.3 — จำค่าลง flash + XIP guard, NTP, กฎ, ฟอนต์ไทย, Node-RED pack
- [x] v1.4 — Edge AI Studio, IMU 50 Hz, หน้าเว็บ gzip
- [x] v1.5 — Modbus RTU ผ่าน RS-485
- [ ] Bluetooth LE — แดชบอร์ดผ่าน Web Bluetooth และตั้ง Wi-Fi ผ่าน BLE
- [ ] อัปเดตเฟิร์มแวร์จากหน้าเว็บ (OTA)
- [ ] OPTIGA™ Trust M บน mikroBUS สำหรับกุญแจ TLS
- [ ] USB HID: คีย์บอร์ด เมาส์ เครื่องสแกนบาร์โค้ด
- [ ] ขาแบบ Arduino และเซนเซอร์ I2C ภายนอก (เช่น BME280)

## การมีส่วนร่วม

ยินดีรับ issue, รายงานผลทดสอบจากบอร์ด และ pull request — อ่าน [CONTRIBUTING.md](CONTRIBUTING.md) และ [SECURITY.md](SECURITY.md)
สิ่งที่ควรแก้ในโค้ดของ Infineon หรือ TESAIoT บันทึกไว้ที่ [docs/upstream](docs/upstream/README.md)

## การอ้างอิง

ถ้าเฟิร์มแวร์นี้ช่วยงานในรายวิชา โครงงาน วิทยานิพนธ์ หรือบทความของคุณ กรุณาอ้างอิง — ปุ่ม **Cite this repository** ของ GitHub
สร้างจาก [CITATION.cff](CITATION.cff)

> N. Kasamsumran, *AIoT PSoC Edge E84 by NKR ESID CUEE* (version 1.5.0), Embedded Systems and IC Design (ESID) Research Laboratory,
> Department of Electrical Engineering, Faculty of Engineering, Chulalongkorn University, 2026.
> https://github.com/myelosoft/cuee-aiot-e84

## ไลเซนส์

- โค้ดแอปพลิเคชัน หน้าเว็บ เครื่องมือ และเอกสาร: **Apache-2.0** ([LICENSE](LICENSE), [NOTICE](NOTICE))
- ส่วนของบุคคลที่สามใช้ไลเซนส์ของตัวเอง — BSP และ patch จาก TESAIoT SDK (Apache-2.0), ส่วนของ Infineon (ไลเซนส์/EULA ของ Infineon),
  LittleFS (BSD-3), ข้อมูล BMI270 ของ Bosch (BSD-3), ฟอนต์ Sarabun (OFL 1.1) ดู [docs/CREDITS.md](docs/CREDITS.md)
- **โมเดล YOLOv8n ที่ติดมา (`proj_cm55/vision/models/model_*.c`) เป็น AGPL-3.0** (Ultralytics) การแจกจ่ายเฟิร์มแวร์ที่มีโมเดลนี้
  มีเงื่อนไขของ AGPL-3.0 — ดู [Vision → ไลเซนส์ของโมเดล](docs/th/05-vision.md#56-ไลเซนส์ของโมเดล)

## เครดิต

พัฒนาโดย **อาจารย์ ดร.ณัทกร เกษมสำราญ (Dr. Natthakorn Kasamsumran, NKR)**
ห้องปฏิบัติการวิจัย Embedded Systems and IC Design (ESID) ภาควิชาวิศวกรรมไฟฟ้า คณะวิศวกรรมศาสตร์ จุฬาลงกรณ์มหาวิทยาลัย

### กิตติกรรมประกาศ

- **ผศ. ดร.สุรีย์ พุ่มรินทร์ (Asst. Prof. Dr. Suree Pumrin, SPR)** ห้องปฏิบัติการวิจัย ESID ผู้ร่วมรับ TESAIoT Development Kit จาก TESA
- โครงการ TESAIoT ของสมาคมสมองกลฝังตัวไทย (TESA) สำหรับ board support package, patch และความรู้เรื่องบอร์ด
- Infineon Technologies สำหรับ ModusToolbox และ code example ต่าง ๆ

“PSoC” และ “OPTIGA” เป็นเครื่องหมายการค้าของ Infineon Technologies AG · โปรเจกต์นี้ไม่ได้เป็นส่วนหนึ่งหรือได้รับการรับรองจาก
Infineon หรือ TESA
