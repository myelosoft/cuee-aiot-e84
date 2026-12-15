# Node-RED flow pack — AIoT PSoC Edge E84

> English: see [Node-RED and PC tools](../../docs/en/11-node-red-and-tools.md). ภาษาไทยด้านล่าง หรือ [docs/th](../../docs/th/11-node-red-and-tools.md)

ชุด flow สำเร็จรูปสำหรับ Node-RED: import แล้วกด Deploy ได้เลย ไม่ต้องเขียนโค้ด

| ไฟล์ | ต้องติดตั้งเพิ่ม | มีอะไร |
|---|---|---|
| `cuee-e84-basic.json` | ไม่ต้อง (core nodes) | รับ telemetry/สถานะ/event, มีคนเข้า → ข้อความภาษาไทยบนจอ LCD, กล้องเห็นคน → LED 1, ร้อนเกิน 32 °C → แจ้งเตือน, บันทึก CSV, ปุ่มสั่งงาน 7 ปุ่ม, ตั้งเวลา 18:00 ทุกวัน |
| `cuee-e84-dashboard.json` | `@flowfuse/node-red-dashboard` (Dashboard 2.0) | หน้า dashboard: gauge อุณหภูมิ/ความชื้น/ทิศ/เสียง, กราฟย้อนหลัง 1 ชม., radar + กล้อง, สวิตช์ LED, เลือกโหมด RGB, พิมพ์ข้อความขึ้นจอ, ปุ่ม calibrate, popup เมื่อ rule บนบอร์ดทำงาน |

## ใช้งาน

1. บนบอร์ด: เว็บ → การ์ด MQTT → เปิดใช้งาน, เลือก broker, เปิด **commands** (ถ้าจะสั่งงานจาก Node-RED)
2. Node-RED → เมนู ☰ → **Import** → เลือกไฟล์ `.json` → Import
3. ดับเบิลคลิก node MQTT ตัวใดก็ได้ → แก้ **MQTT broker (edit me)** ให้เป็น broker เดียวกับบอร์ด (ค่าเริ่มต้น `test.mosquitto.org:1883`)
4. **Deploy** — ตัว dashboard เปิดที่ `http://<เครื่อง node-red>:1880/dashboard`

flow ฟัง topic `cuee/+/...` จึงเจอบอร์ดที่ใช้ base topic ค่าเริ่มต้นอัตโนมัติ (บอร์ดแรกที่ส่ง telemetry มาจะถูกจำไว้เป็นปลายทางของคำสั่ง)
ถ้าเปลี่ยน base topic บนบอร์ด ให้แก้ `cuee/+` ใน node MQTT-in หรือแก้ `BASE` ใน `gen_flows.py` แล้วรัน `python3 gen_flows.py`

## ยังไม่มีบอร์ด? ใช้ตัวจำลอง

```bash
pip install paho-mqtt
python3 tools/mqtt_board_sim.py                 # ส่งขึ้น test.mosquitto.org เป็น cuee/e84-sim01
python3 tools/mqtt_board_sim.py --host 192.168.1.50 --interval 2
```

ตัวจำลองส่ง topic/JSON เหมือน firmware จริงทุกตัว รับคำสั่ง (led, lcd, rgb, vision, compass/reset) และตอบที่ `reply/<ชื่อ>` แบบเดียวกัน รวมถึงปฏิเสธคำสั่งตั้งค่า Wi-Fi/MQTT ด้วย 403 เหมือนบอร์ด

## คำสั่งที่ส่งได้ (`<base>/cmd/<ชื่อ>`, payload เป็น JSON หรือ `a=1&b=2`)

| ชื่อ | ตัวอย่าง payload |
|---|---|
| `led` | `{"i":0,"on":1}` · `{"i":1,"toggle":1}` |
| `led0` / `led1` | `ON` · `OFF` · `TOGGLE` |
| `lcd` | `{"toast":"สวัสดี"}` · `{"page":5}` |
| `rgb` | `{"mode":3}` (0 Manual, 1 Pots, 2 Compass, 3 Radar, 4 Sound) |
| `vision` | `{"enable":1,"mode":"detect","conf":50}` |
| `compass/reset` | `{"go":1}` |
| `state` | (ว่าง) → ได้ค่าเซนเซอร์ทั้งหมดที่ `reply/state` |

ทดสอบแล้วกับ Node-RED 5.0.10 + Dashboard 2.0 v1.39.0 + broker ในเครื่อง (aedes) + ตัวจำลอง
