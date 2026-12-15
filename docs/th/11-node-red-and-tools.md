# 11. Node-RED และเครื่องมือบน PC

[สารบัญ](README.md) · [English](../en/11-node-red-and-tools.md)

## 11.1 Node-RED flow pack

![Node-RED dashboard](../images/nodered_dashboard.png)

flow สำเร็จรูปใน `tools/node-red/` (รายละเอียดใน [`tools/node-red/README.md`](../../tools/node-red/README.md))

| ไฟล์ | ต้องติดตั้งเพิ่ม | มีอะไร |
|---|---|---|
| `cuee-e84-basic.json` | ไม่ต้อง (core nodes) | รับ telemetry/สถานะ/event/คำตอบ; มีคนเข้า → ข้อความไทยบนจอ; กล้องเห็นคน → LED 1; ร้อนเกิน → แจ้งเตือน; บันทึก CSV (ใช้เป็นข้อมูลเทรน ML ได้); ปุ่มสั่งงาน 7 ปุ่ม; ตั้งเวลา 18:00 ทุกวัน |
| `cuee-e84-dashboard.json` | `@flowfuse/node-red-dashboard` (Dashboard 2.0) | gauge, กราฟ 1 ชม., เรดาร์/กล้อง, สวิตช์ LED, โหมด RGB, พิมพ์ข้อความขึ้นจอ, ปุ่ม calibrate/detect, กลุ่ม *On-board AI*, popup เมื่อกฎบนบอร์ดทำงาน |

**ใช้งาน**

1. บนบอร์ด: การ์ด MQTT → เปิดใช้งาน เลือก broker และเปิด *accept commands* ไว้ถ้าจะสั่งงานจาก Node-RED
2. Node-RED → เมนู ☰ → **Import** → เลือกไฟล์ `.json`
3. ดับเบิลคลิก node MQTT ตัวใดก็ได้ → แก้ **MQTT broker (edit me)** ให้เป็น broker เดียวกับบอร์ด
4. **Deploy** — dashboard เปิดที่ `http://<เครื่อง node-red>:1880/dashboard`

flow ฟัง `cuee/+/…` จึงเจอบอร์ดที่ใช้ base topic ค่าเริ่มต้นเองโดยไม่ต้องพิมพ์ ID (บอร์ดแรกที่ส่ง telemetry มาจะเป็นปลายทางของคำสั่ง)
ถ้าเปลี่ยน base topic ให้แก้ `cuee/+` ใน node MQTT-in หรือแก้ `BASE` ใน `gen_flows.py` แล้วรัน `python3 gen_flows.py`

ทดสอบแล้วกับ Node-RED 5.0.10, Dashboard 2.0 v1.39.0, broker ในเครื่อง และตัวจำลองบอร์ด

## 11.2 ตัวจำลองบอร์ด (MQTT)

ยังไม่มีบอร์ด หรือมีนิสิต 30 คนแต่บอร์ด 10 ตัว? ตัวจำลองส่ง topic และ JSON แบบเดียวกับเฟิร์มแวร์ และตอบคำสั่งด้วยกติกาเดียวกัน
(รวมการปฏิเสธคำสั่งตั้งค่าด้วย 403)

```bash
pip install paho-mqtt
python3 tools/mqtt_board_sim.py                                  # test.mosquitto.org → cuee/e84-sim01/...
python3 tools/mqtt_board_sim.py --host 192.168.1.50 --id e84-lab01 --interval 2
python3 tools/mqtt_board_sim.py --host xxx.s1.eu.hivemq.cloud --port 8883 --tls --user me --password secret
```

ตัวเลือก: `--host`, `--port`, `--tls`, `--insecure`, `--user`, `--password`, `--id`, `--base`, `--interval`, `--tz`

## 11.3 mock server ของหน้าเว็บ (HTTP)

แก้หน้าเว็บโดยไม่ต้องมีบอร์ด

```bash
python3 tools/dashboard_mock_server.py
# เปิด http://127.0.0.1:8765/
```

เสิร์ฟหน้าเว็บและตอบทุก `/api/...` ด้วยข้อมูลทดสอบที่ขยับได้ รวมถึง AI Studio และ Modbus จำลอง
แก้หน้าเว็บเสร็จให้รัน `python3 tools/embed_web.py` แล้ว build ใหม่ (ดู[คู่มือนักพัฒนา](13-developer-guide.md#133-แก้หน้าเว็บ))

## 11.4 เครื่องมือ Edge AI (Python)

`tools/ai/cuee_ai.py` — เทรน ประเมิน deploy และดึงข้อมูลดิบนอกเบราว์เซอร์ ดู [Edge AI](06-edge-ai.md#65-ไปต่อด้วย-python)

## 11.5 ตัวแปลงโมเดล Vision

`tools/vision/pt2fw.py` — `.pt` ของ Ultralytics → int8 → Vela → `model_*.c` ดู [Vision](05-vision.md#54-ใช้โมเดลของตัวเอง)

## 11.6 สคริปต์ทำ release

```bash
./tools/make_release.sh            # แพ็กผล build ที่มีอยู่
./tools/make_release.sh --build    # build ก่อน
```

ได้ `dist/cuee-e84-v<เวอร์ชัน>/` และ `dist/cuee-e84-v<เวอร์ชัน>.zip`: hex สำหรับ flash, ELF ของแต่ละคอร์ไว้ debug,
flow ของ Node-RED, ตัวจำลองและเครื่องมือ AI, README, เครดิต และ `SHA256SUMS`
flash hex ด้วย ModusToolbox Programmer หรือใช้ `make program` จากซอร์ส

## 11.7 เว็บไซต์ของโปรเจกต์

เว็บไซต์ที่ **https://myelosoft.github.io/cuee-aiot-e84/** มีสามส่วน สร้างจาก repo นี้ทั้งหมดด้วย `tools/build_site.py`

| ส่วน | ซอร์ส | ที่อยู่ |
|---|---|---|
| หน้าแรกพร้อมทัวร์บอร์ดแบบกดดูทีละจุด (ไทย / อังกฤษ) | `site/index.html`, `site/assets/` | `/` |
| เดโมสด: หน้าแดชบอร์ดตัวจริงต่อกับบอร์ดจำลองในเบราว์เซอร์ | `proj_cm33_ns/web/` + `site/demo/mock-api.js` | `/demo/` |
| เว็บเอกสารที่ค้นหาได้ (Material for MkDocs) | `docs/` + `site/mkdocs.yml` | `/docs/th/`, `/docs/en/` |

```bash
pip install "mkdocs==1.6.1" "mkdocs-material==9.7.7"
python3 tools/build_site.py --serve      # build แล้วเปิด http://127.0.0.1:8000/cuee-aiot-e84/
python3 tools/build_site.py --no-docs    # เฉพาะหน้าแรกและเดโม ไม่ต้องลงแพ็กเกจเพิ่ม
```

`.github/workflows/pages.yml` build และเผยแพร่เว็บใหม่ทุกครั้งที่ push เข้า `main` แล้วมีการแก้เอกสาร เว็บไซต์ หรือหน้าแดชบอร์ด
(ตั้งค่าครั้งเดียว: *Settings → Pages → Source: GitHub Actions*) การ build เอกสารเป็นโหมด strict ลิงก์หรือ anchor ที่เสียจะทำให้ build ไม่ผ่าน
`site/demo/mock-api.js` ทำงานแบบเดียวกับ `tools/dashboard_mock_server.py` เมื่อ API เปลี่ยน ให้แก้ทั้งสองไฟล์

