# 12. Web API

[สารบัญ](README.md) · [English](../en/12-web-api.md)

ทุกปุ่มบนแดชบอร์ดคือคำขอ HTTP หนึ่งครั้ง อะไรที่กดได้ก็เขียนสคริปต์สั่งได้ รับพารามิเตอร์ทั้งแบบ query string
และ body แบบ `application/x-www-form-urlencoded` คำตอบเป็น JSON เว้นแต่ระบุไว้

## 12.1 endpoint

| Method | Path | พารามิเตอร์ | ผล |
|---|---|---|---|
| GET | `/` | — | หน้าแดชบอร์ด (gzip) |
| GET | `/api/state` | — | ค่าทุกเซนเซอร์ + สถานะเครือข่าย |
| GET | `/api/info` | — | ชื่อและเวอร์ชันเฟิร์มแวร์ |
| POST | `/api/led` | `i=0\|1` และ `on=0\|1` หรือ `toggle=1` | LED บน SoM |
| POST | `/api/rgb` | `mode=0..4` \| `fill=0..7` \| `clear=1` \| `x=&y=&c=` | RGB matrix |
| POST | `/api/lcd` | `page=0..5` \| `toast=<ข้อความ>` | เปลี่ยนหน้าจอ / ขึ้นข้อความบนจอ |
| POST | `/api/compass/reset` | — | เริ่มคาลิเบรตเข็มทิศใหม่ |
| POST | `/api/wifi/scan` | — | สั่งสแกน |
| GET | `/api/wifi/list` | — | ผลสแกนล่าสุด |
| POST | `/api/wifi/join` | `ssid=&pass=` | ต่อเราเตอร์ |
| POST | `/api/wifi/ap` | `on=0\|1` | เปิด/ปิดเครือข่าย setup |
| POST | `/api/wifi/forget` | — | ลบ Wi-Fi ที่บันทึกไว้ |
| GET | `/api/vision` | — | สถานะกล้อง/NPU, เวลา, กล่อง (พิกัดในภาพ 320×240) หรือ top-5 |
| POST | `/api/vision` | `enable=0\|1`, `mode=classify\|detect`, `conf=5..95`, `opts=0..15` | เริ่ม/หยุด, โหมด, threshold, ตัวเลือกภาพ (bit: 1 Bytes, 2 R⇄B, 4 Mirror, 8 Flip) |
| GET | `/api/vision/frame` | — | ภาพล่าสุด 160×120 RGB565 little-endian (ไบต์ดิบ 38 400) |
| GET | `/api/mqtt` | — | การตั้งค่า MQTT (ไม่ส่งรหัสผ่านกลับ), สถานะ, จำนวนข้อความ, client id / topic ที่ใช้จริง |
| POST | `/api/mqtt` | `enable= host= port= tls=0\|1\|2 user= pass= id= base= interval= ha= cmd=` | ตั้งค่าแล้วต่อใหม่ (ส่งเฉพาะช่องที่เปลี่ยน) |
| POST | `/api/mqtt/ca` | body = PEM (`text/plain`) หรือ `?clear=1` | CA ของ broker ที่ตั้งเอง |
| GET / POST | `/api/modbus` | `en= baud= parity=N\|E\|O stop= tmo= mqttw=` | สถานะ Modbus / ตั้งพอร์ต ([Modbus](08-modbus.md)) |
| GET / POST | `/api/modbus/points` | body = 1 จุดต่อบรรทัด | รายการจุด |
| POST | `/api/modbus/request` | `slave= fc= addr= count=` | ส่งคำสั่งเดียว |
| POST | `/api/modbus/write` | `slave= addr= value=` หรือ `fc=16 values=` | เขียน |
| POST | `/api/modbus/scan` | `from= to= fc= addr=` | สแกน |
| GET | `/api/ai` | — | โมเดล Edge AI, label, ความน่าจะเป็น, เวลาคำนวณ ([Edge AI](06-edge-ai.md)) |
| POST | `/api/ai/capture` | `src=motion\|sound\|radar` | ข้อมูลดิบหนึ่งหน้าต่าง (binary) |
| POST | `/api/ai/model` | `src=` + body = `.cai` (≤ 128 KB) | โหลด + บันทึกโมเดล |
| POST | `/api/ai/unload` | `src=` | เอาโมเดลออก |
| POST | `/api/ai/threshold` | `src=&thr=0..100` | ความมั่นใจขั้นต่ำ |
| GET | `/api/rules` | — | กฎทั้งหมด + สถานะสด + ตัวแปรพร้อมค่าปัจจุบัน ([กฎ](09-rules.md)) |
| POST | `/api/rules` | body = 1 กฎต่อบรรทัด (`text/plain`) | แทนที่กฎทั้งหมด (ผิดบรรทัดไหนบอกเลขบรรทัด กฎเดิมไม่เปลี่ยน) |
| GET / POST | `/api/time` | `server=` `tz=` (นาที, −720..840) | เวลา, โซน, สถานะ NTP |
| GET | `/api/storage` | — | สถานะ volume, พื้นที่, จำนวนครั้งที่เขียน, ไฟล์ที่บันทึก |
| POST | `/api/settings/reset` | `confirm=yes` | ลบค่าที่บันทึกทั้งหมด |
| POST | `/api/storage/format` | `confirm=yes` | ล้างทั้ง volume |

## 12.2 ตัวอย่าง

```bash
B=http://192.168.1.57
curl $B/api/state
curl -X POST "$B/api/rgb?mode=2"                         # RGB matrix เป็นเข็มทิศ
curl -X POST $B/api/lcd --data-urlencode "toast=สวัสดี"   # ข้อความไทยบนจอ
curl -X POST $B/api/vision -d enable=1 -d mode=detect     # เปิด detection
curl $B/api/vision                                        # อ่านผล
```

Python:

```python
import requests
B = "http://192.168.1.57"
s = requests.get(f"{B}/api/state", timeout=5).json()
print(s["temp_c"], s["humidity_pct"])
requests.post(f"{B}/api/led", data={"i": 0, "on": 1}, timeout=5)
```

## 12.3 ใครเรียกอะไรได้

| ผู้เรียก | อนุญาต |
|---|---|
| หน้าเว็บ / HTTP ในวง LAN | ทุกอย่าง |
| MQTT `<base>/cmd/…` | ทุกอย่าง ยกเว้น `wifi/*`, `mqtt/*`, `storage/*`, `settings/*`, `rules`, `time`, `ai/*` และการตั้งค่า Modbus; `modbus/write` เฉพาะเมื่อติ๊ก *allow writes* |
| กฎอัตโนมัติ | การกระทำตามรายการใน[กฎ](09-rules.md) เปลี่ยน Wi-Fi, MQTT, เวลา หรือกฎไม่ได้ |

HTTP ไม่มีการยืนยันตัวตน ให้ใช้บอร์ดในเครือข่ายที่ไว้ใจได้ ดู [SECURITY.md](../../SECURITY.md)
