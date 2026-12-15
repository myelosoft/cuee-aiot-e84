# 10. การจำค่าและเวลา

[สารบัญ](README.md) · [English](../en/10-storage-and-time.md)

## 10.1 อะไรถูกบันทึกลง flash

ไฟล์อยู่ใน `/cuee/` บน volume LittleFS ใน QSPI flash ภายนอก

| ไฟล์ | บันทึกเมื่อ |
|---|---|
| `wifi.cfg` | join สำเร็จหลังกด *Join* (เว็บหรือจอ) — บูตครั้งต่อไปใช้ค่านี้แทน `app_config.h` |
| `mqtt.cfg`, `mqtt_ca.cfg` | กด *Save & connect* / อัปโหลด CA ในการ์ด MQTT (รวมรหัสผ่านและ CA) |
| `time.cfg` | กด *Save* ในการ์ด Time & storage (NTP server, โซนเวลา) |
| `rules.cfg` | เพิ่ม แก้ ลบ เปิด หรือปิดกฎ |
| `modbus.cfg`, `mbpts.cfg` | ค่าพอร์ตและรายการจุดของ Modbus เปลี่ยน |
| `ai_motion.cai`, `ai_sound.cai`, `ai_radar.cai` | กด *Deploy* ใน AI Studio (หนึ่งโมเดลต่อแหล่ง) |
| `ai_thr_<n>.cfg` | threshold ความมั่นใจของ AI แหล่งนั้นเปลี่ยน |

ปุ่มในการ์ด **Time & storage**: *Reset settings* ลบทุกอย่างข้างบน (หลังรีสตาร์ทบอร์ดกลับไปใช้ค่าใน `app_config.h`),
*Format flash* ล้างทั้ง volume · ปุ่ม *Forget saved* ในการ์ด Wi-Fi ลบเฉพาะไฟล์ Wi-Fi · การ์ดยังแสดงสถานะ volume,
พื้นที่ว่าง, จำนวนครั้งที่เขียน และไฟล์ที่บันทึก

## 10.2 ทำงานอย่างไร — XIP guard

ทั้ง CM33 และ CM55 รันโค้ดตรงจาก QSPI flash ตัวเดียวกับที่เก็บไฟล์ (execute-in-place, XIP) ระหว่างลบหรือเขียน flash
ชิปอ่านไม่ได้ ถ้า CM55 กำลังรันจาก flash อยู่จะค้างทันที วิธีแก้ (“XIP guard” แนวเดียวกับ TESAIoT)

1. CM33 ขอให้ CM55 **จอด** ผ่านหน่วยความจำร่วม CM55 ปิด interrupt แล้ววนรอในฟังก์ชันที่อยู่ใน **ITCM** (RAM ในคอร์)
2. CM33 ลบ/เขียน flash ด้วยโค้ดที่อยู่ใน RAM (linker script วางไดรเวอร์ SMIF และ serial-memory ไว้ใน RAM)
3. CM33 ปล่อย CM55 กลับไปทำงาน

ส่วนที่เฟิร์มแวร์นี้ทำเพิ่ม

- CM55 **ไม่ยอมจอดระหว่าง NPU กำลังประมวลผล** — Ethos-U55 อ่านน้ำหนักโมเดลจาก flash เอง หยุด CPU ไม่ได้หยุด NPU
  การเขียนจะรอจนเฟรมนั้นเสร็จ
- การเปลี่ยนค่าถี่ ๆ ถูก **รวมไว้ 0.5 s** แล้วเขียนครั้งเดียว
- เขียนแบบ **atomic** (เขียนไฟล์ชั่วคราวแล้ว rename) และลองใหม่เองถ้าไม่สำเร็จ
- ระหว่างลบ block จอ LCD อาจนิ่งไม่ถึง 1 วินาที นาน ๆ ครั้ง เพราะเขียนเฉพาะตอนค่าเปลี่ยน

volume อยู่ที่ QSPI offset `0x00C00000–0x04000000` (208 block × 256 KB) ตำแหน่งและรูปแบบเดียวกับ TESAIoT SDK
จึงไม่ทับโค้ดของอีกเฟิร์มแวร์ และสลับไปมาได้โดยไฟล์ยังอยู่

**อย่า** ใช้ flash เก็บ log ถี่ ๆ (เช่น ทุกวินาที) ให้ส่งข้อมูลออกไปเก็บผ่าน MQTT หรือ Node-RED แทน

### ใช้จากโค้ดของตัวเอง

```c
bool ok = storage_write("/cuee/myfile", buf, len);  /* atomic ผ่าน XIP guard ให้แล้ว */
int  n  = storage_read("/cuee/myfile", buf, cap);   /* -1 = ไม่มีไฟล์ */
settings_put("mykey", text, strlen(text));          /* /cuee/mykey.cfg รวมการเขียนให้ เหมาะกับค่าที่เปลี่ยนบ่อย */
settings_get("mykey", buf, cap);
```

เรียกจาก task ที่ priority ต่ำ เพราะการลบ block ใช้เวลา

## 10.3 นาฬิกา (NTP)

เมื่อต่อเน็ตได้ บอร์ดขอเวลาจาก NTP server (ค่าเริ่ม `pool.ntp.org`) ทุก 1 ชั่วโมง ตั้ง RTC เป็น UTC แล้วแสดงตามโซนที่เลือก
(ค่าเริ่ม UTC+07:00) เวลาถูกใช้ใน telemetry (`ts`, `time`), MQTT event, กฎที่ใช้ชั่วโมง/นาที/วัน, หัวของหน้าเว็บ
และการตรวจวันหมดอายุใบรับรองของ TLS

ก่อนได้เวลาครั้งแรก นาฬิกาเริ่มจากเวลาที่ build เฟิร์มแวร์ กฎที่อิงเวลาจึงยังไม่ทำงาน

- เว็บ: การ์ด **Time & storage** → NTP server และโซนเวลา → *Save*
- API: `GET /api/time`, `POST /api/time` ด้วย `server=` และ `tz=` (นาทีจาก UTC, −720…840; ไทย = 420)
- ค่าเริ่มต้น: `TIME_NTP_SERVER` และ `TIME_TZ_MIN` ใน `app_config.h`
- ถ้าเครือข่ายบล็อก UDP พอร์ต 123 ให้ใช้ NTP server ในวง LAN หรือลอง `time.google.com` / `th.pool.ntp.org`
- เป็น SNTP ธรรมดา (ไม่ตรวจลายเซ็นของเวลา)
