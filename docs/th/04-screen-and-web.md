# 4. หน้าจอและเว็บแดชบอร์ด

[สารบัญ](README.md) · [English](../en/04-screen-and-web.md)

บอร์ดมีหน้าใช้งานสองแบบที่แสดงข้อมูลชุดเดียวกันและรับคำสั่งแบบเดียวกัน คือหน้าจอสัมผัสและเว็บแดชบอร์ด
ส่วน serial console ใช้สำหรับวินิจฉัยปัญหา

## 4.1 หน้าจอสัมผัส (LCD)

![หน้าจอ LCD](../images/lcd_pages.png)

แตะแท็บด้านซ้ายเพื่อสลับหน้า

| หน้า | แสดง / ทำอะไร |
|---|---|
| **Home** | ค่าหลัก, QR code (เครือข่าย setup ในโหมด Setup, ที่อยู่แดชบอร์ดเมื่อต่อเน็ตแล้ว), สถานะ MQTT มุมขวาล่าง, แถบ Edge AI (label และความมั่นใจล่าสุดของ motion, sound, radar) |
| **Motion** | กราฟ accel/gyro สด, pitch และ roll, ทิศเข็มทิศ, ปุ่ม *Calibrate compass* |
| **Env** | อุณหภูมิ ความชื้น ความดัน ความสูง พร้อมกราฟย้อนหลัง |
| **Board** | ลูกบิด ปุ่ม CapSense สวิตช์ LED โหมดและสีของ RGB matrix |
| **Wi-Fi** | scan และ join (คีย์บอร์ดบนจอ), เปิด/ปิด SoftAP, IP, สวิตช์ MQTT |
| **Vision** | ภาพกล้อง (ขยาย 1.5 เท่า), กรอบ detection หรือ top-5, เวลา NPU, inference/s, fps ของกล้อง, Mirror/Flip |

![หน้า Home พร้อม Edge AI](../images/lcd_home_ai.png)

- UI ใช้ LVGL 9 วาดด้วยซอฟต์แวร์ที่ 800×480
- ข้อความ (toast) และชื่อ Wi-Fi เป็น **ภาษาไทย** ได้ ฝังฟอนต์ Sarabun (16 และ 20 px) ไว้ ส่วนอักษรละตินใช้ Montserrat
  toast ยาวได้ 95 ไบต์ (ภาษาไทยราว 31 ตัวอักษร) และไม่ถูกตัดกลางตัวอักษร
- เปลี่ยนหน้าได้จากเว็บ คำสั่ง MQTT หรือกฎอัตโนมัติ

![ข้อความภาษาไทยบนจอ](../images/lcd_thai.png)

## 4.2 เว็บแดชบอร์ด

![เว็บแดชบอร์ด](../images/web_dashboard.png)

เปิด `http://<ip ของบอร์ด>/` (หรือ `http://192.168.10.1/` บนเครือข่าย setup) ในเบราว์เซอร์ใดก็ได้ ไม่ต้องติดตั้งอะไร
และใช้ได้โดยไม่มีอินเทอร์เน็ต เพราะหน้าเว็บฝังอยู่ในเฟิร์มแวร์และส่งแบบ gzip (ราว 32 KB)

| การ์ด | เนื้อหา |
|---|---|
| **Vision** | เริ่ม/หยุด, Classify/Detect, threshold, ภาพสด 160×120 พร้อมกรอบ, top-5, เวลา NPU, ตัวเลือกภาพ |
| **Motion** | ความเร่งและไจโรพร้อมกราฟ, pitch/roll |
| **Compass** | หน้าปัดทิศ, µT, สถานะการคาลิเบรต และปุ่ม *Calibrate* |
| **Environment** | อุณหภูมิ ความชื้น ความดัน ความสูง |
| **Radar** | presence, motion และ energy พร้อมกราฟ |
| **Microphone** | ระดับเสียง (RMS และ peak dBFS) |
| **QWA309 base board** | ลูกบิด, SW5/SW6, ปุ่มและ slider ของ CapSense |
| **Controls** | LED1/LED2, หน้าของจอ, “Message to the LCD” (พิมพ์ภาษาไทยได้) |
| **RGB matrix 16×8** | โหมด (Manual, Pots, Compass, Radar, Sound), เติมสี, ล้าง, วาดทีละพิกเซล |
| **Wi-Fi** | สถานะ, scan, join, SoftAP, *Forget saved* |
| **MQTT** | ปุ่ม broker สำเร็จรูป, host/port/security/user/password, client id, topic prefix, คาบส่ง, Home Assistant, accept commands, CA ของตัวเอง, คำสั่ง `mosquitto_sub` พร้อมใช้ — ดู [MQTT](07-mqtt.md) |
| **AI Studio** | เก็บข้อมูล เทรน ทดสอบ และ deploy โมเดล Edge AI — ดู [Edge AI](06-edge-ai.md) |
| **Automation rules** | ตัวอย่าง, ตัวสร้างกฎ, สถานะกฎแบบสด — ดู [กฎ](09-rules.md) |
| **Modbus RTU** | พอร์ต, จุด, ค่า, เครื่องมือ — ดู [Modbus](08-modbus.md) |
| **Time & storage** | นาฬิกา, NTP server, โซนเวลา, สถานะ flash, ไฟล์ที่บันทึก, *Reset settings*, *Format flash* — ดู [การจำค่าและเวลา](10-storage-and-time.md) |
| **System** | เวอร์ชันเฟิร์มแวร์, heap ของ CM33 (ว่าง/ต่ำสุด), fps ของจอ, อุณหภูมิ IMU, จำนวนคำขอ HTTP, MAC |

> **ความปลอดภัย:** แดชบอร์ดไม่มีการล็อกอินและไม่มี HTTPS ใช้ในเครือข่ายแล็บหรือห้องเรียน ไม่ควรเปิดสู่อินเทอร์เน็ต
> ดู [SECURITY.md](../../SECURITY.md)

## 4.3 Wi-Fi และเครือข่าย setup (SoftAP)

![โหมด setup บนจอ](../images/lcd_setup_mode.png)

- ถ้ายังไม่มีเครือข่ายที่บันทึกไว้ หรือต่อเครือข่ายที่บันทึกไว้ไม่ได้ บอร์ดจะเปิด **เครือข่าย setup** `CUEE-E84-xxxx`
  (4 หลักท้ายของ MAC) รหัส `cuee1234` ที่อยู่ `192.168.10.1` ช่อง 6
- ระหว่าง join เราเตอร์ เครือข่าย setup จะดับชั่วคราวเพราะต้องเปลี่ยนช่อง (วิทยุมีตัวเดียว) ถ้า join ไม่สำเร็จจะกลับมาเอง
- เปิดเครือข่าย setup เองได้ (จอหรือเว็บ) จะใช้ช่องเดียวกับเราเตอร์
- หลัง join สำเร็จ เครือข่ายถูกบันทึกลง flash (`/cuee/wifi.cfg`) ปุ่ม *Forget saved* ในการ์ด Wi-Fi ลบออก
- ค่าเริ่มต้นอยู่ใน `proj_cm33_ns/app_config.h` (`WIFI_AP_*`, `WIFI_STA_*`)

## 4.4 serial console

115200 8N1 ที่พอร์ต KitProg3 บรรทัดที่มีประโยชน์

| ขึ้นต้นด้วย | ความหมาย |
|---|---|
| `[HB]` | ทุก 10 วินาที: uptime, จำนวน task, heap, bitmap เซนเซอร์, สถานะ CM55, IP, สถานะ MQTT |
| `[SENS]`, `[BMM350]` | การเริ่มเซนเซอร์ |
| `[NET]` | Wi-Fi และ SoftAP |
| `[MQTT]` | การเชื่อมต่อ broker และข้อผิดพลาด |
| `[FS]`, `[CFG]` | ระบบไฟล์และค่าที่บันทึก |
| `[NTP]` | การตั้งเวลา |
| `[RULE]` | กฎทำงาน |
| `[MB]` | สถานะพอร์ต Modbus |
| `[AI]` | โมเดล Edge AI ถูกโหลด / โหลดกลับ |
| `[BOOT]` | ขั้นตอนเริ่มระบบและข้อผิดพลาดร้ายแรง |

เวลารายงานปัญหา ให้แนบ log ตั้งแต่บูตจนเกิดปัญหา
