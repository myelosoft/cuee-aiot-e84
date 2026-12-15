# 3. สถาปัตยกรรม

[สารบัญ](README.md) · [English](../en/03-architecture.md)

## 3.1 เป้าหมายของการออกแบบ

1. **เปิดและเป็นของเราเอง** โค้ดแอปพลิเคชันทั้งหมดเป็นภาษา C อยู่ใน repo นี้ build ด้วย ModusToolbox,
   ไลบรารีเปิดของ Infineon, FreeRTOS, lwIP, mbed TLS และ LVGL 9 จึงอ่าน แก้ และใช้สอนได้ทุกชั้น
2. **หนึ่งบัส หนึ่งเจ้าของ** แต่ละบัสเป็นของคอร์เดียว จึงไม่ต้องมี lock ข้ามคอร์ และคอร์หนึ่งไม่มีทางทำให้อีกคอร์ค้าง
3. **ตั้งค่าได้โดยไม่ต้องเขียนโค้ด** Wi-Fi, MQTT, กฎ, จุด Modbus และโมเดล AI ตั้งจากเว็บหรือจอ แล้วบันทึกลง flash
4. **ทดสอบได้โดยไม่มีบอร์ด** service ของ CM33 และ AI engine ของ CM55 คอมไพล์บน PC กับ mock ได้

## 3.2 สามคอร์

```
                    ┌───────────────────────── PSoC Edge E84 ─────────────────────────┐
 USB-UART 115200 ◄──┤ CM33 Secure ──► CM33 Non-secure (FreeRTOS)      CM55 (FreeRTOS) │
                    │  (boot only)    ├ sensor_hub  50 Hz             ├ GFX task: LVGL │
  BMI270 0x68 ─┐    │                 │  BMI270 DPS368 SHT40 (SCB0)   │  จอ + ทัช       │
  DPS368 0x77 ─┼ SCB0 1.8 V ─────────►│  BMM350 (I3C)                 │  CapSense 0x08 │◄─ SCB5 3.3 V
  SHT40  0x44 ─┘    │                 │  ลูกบิด (SAR) ปุ่ม LED          │  RGB mtx 0x10  │
  BMM350 I3C ──────►│                 ├ net_manager (Wi-Fi STA/AP)    ├ radar (SCB3)   │◄─ BGT60TR13C
  CYW55513 SDIO ───►│                 ├ web_server :80 (lwIP)         ├ mic (PDM ch3)  │◄─ ไมค์ PDM
  MQTT broker ◄────►│                 ├ mqtt_client (TCP / TLS)       ├ vision task    │◄─ OV7675 DVP
  NTP server  ◄────►│                 ├ time_sync (SNTP → RTC)        │  + Ethos-U55   │
  RS-485 (SCB7) ◄──►│                 ├ modbus (RTU master)           ├ ai task        │
  QSPI flash  ◄────►│                 ├ rules (ทุก 250 ms)             ├ app_core       │
                    │                 ├ storage / settings (LittleFS) └ xip_guard (ITCM)│
                    │                 ├ ai_link (โมเดล ↔ flash)                          │
                    │                 └ cmd_router                                      │
                    │                     ▲   หน่วยความจำร่วม (app_shared.h)     ▲       │
                    │                     └── seqlock ต่อบล็อก + คิวคำสั่ง 2 ทิศ ─┘       │
                    └──────────────────────────────────────────────────────────────────┘
```

| คอร์ | หน้าที่ | ซอร์ส |
|---|---|---|
| CM33 secure | secure boot, ตั้ง TrustZone แล้วกระโดดไปภาพ non-secure (ขั้นตอนมาตรฐานของ Infineon) | `proj_cm33_s/` |
| CM33 non-secure | เซนเซอร์บน SoM, ลูกบิด/ปุ่ม/LED, Wi-Fi, เว็บเซิร์ฟเวอร์, MQTT, NTP, กฎ, Modbus, ระบบไฟล์บน flash, เก็บโมเดล AI | `proj_cm33_ns/` |
| CM55 | จอ + ทัช (LVGL), CapSense, RGB matrix, เรดาร์, ไมโครโฟน, กล้อง + NPU (Vision), รันโมเดล Edge AI | `proj_cm55/` |

## 3.3 การแบ่งบัส

| บัส | อุปกรณ์ | เจ้าของ |
|---|---|---|
| SCB0 I2C 1.8 V | BMI270, DPS368, SHT40 | CM33 (`sensor_hub`) |
| I3C | BMM350 | CM33 |
| SDIO | Wi-Fi CYW55513 | CM33 |
| SCB7 UART | ตัวรับส่ง RS-485 | CM33 (`modbus`) |
| SMIF (QSPI) | การเขียนไฟล์ลง flash | CM33 (ผ่าน XIP guard) |
| SCB5 I2C 3.3 V | ทัช, CapSense, RGB matrix, SCCB ของกล้อง | CM55 — **GFX task เท่านั้น** |
| SCB3 SPI | เรดาร์ BGT60TR13C | CM55 |
| PDM | ไมโครโฟน | CM55 |
| DVP + DMA | กล้อง OV7675 | CM55 |

เพิ่มอุปกรณ์ใหม่: หาก่อนว่าอยู่บัสไหน แล้วเขียนไดรเวอร์บนคอร์ที่เป็นเจ้าของบัสนั้น

## 3.4 หน่วยความจำร่วม

สองคอร์คุยกันผ่านหน่วยความจำร่วมตำแหน่งตายตัวที่อธิบายไว้ใน [`shared/include/app_shared.h`](../../shared/include/app_shared.h) เท่านั้น

- **หนึ่งบล็อก หนึ่งผู้เขียน** แต่ละบล็อก (ค่าเซนเซอร์, สถานะ CM55, ผล Vision, ผล AI, ring ของ IMU ฯลฯ) มีคอร์เดียวเขียน
  อีกคอร์อ่าน มี **sequence lock** กันการอ่านข้อมูลที่เขียนค้างครึ่ง
- **คิวคำสั่งสองทิศ** CM33 → CM55 เช่น “เปลี่ยนหน้าจอ”, “แสดง toast”, “เปิดกล้อง”, “โหลดโมเดล AI”;
  CM55 → CM33 สำหรับคำขอจากหน้าจอสัมผัส เช่น “ต่อ Wi-Fi นี้”
- **บัฟเฟอร์แลกเปลี่ยน AI (128 KB)** ใช้ส่งโมเดล AI และข้อมูลดิบที่อัดระหว่างสองคอร์
- **ไม่ต้องทำ cache maintenance** BSP ตั้งช่วงนี้เป็น non-cacheable บน CM55 อยู่แล้ว
- **ตรวจเวอร์ชัน** เพิ่ม `APP_SHARED_VERSION` ทุกครั้งที่โครงสร้างเปลี่ยน แต่ละคอร์ไม่ยอมใช้บล็อกที่อีกฝั่งเขียนด้วยเวอร์ชันอื่น
  บอร์ดที่อัปเดตไม่ครบจึงแจ้งผิดพลาดชัด ๆ แทนที่จะอ่านค่าขยะ

## 3.5 task หลัก

| คอร์ | task / module | คาบ / ตัวกระตุ้น | งาน |
|---|---|---|---|
| CM33 | `sensor_hub` | 20 ms (IMU, ลูกบิด, ปุ่ม); 1 s (DPS368, SHT40) | อ่านเซนเซอร์บน SoM แล้วเผยแพร่ |
| CM33 | `net_manager` | เหตุการณ์ | join/ลองใหม่, SoftAP, scan |
| CM33 | `web_server` | คำขอ | HTTP พอร์ต 80, หน้าเว็บ gzip, JSON API |
| CM33 | `mqtt_client` | เหตุการณ์ + คาบ telemetry | เชื่อมต่อ, publish, รับคำสั่ง, Home Assistant discovery |
| CM33 | `time_sync` | ทุกชั่วโมง | SNTP → RTC |
| CM33 | `rules` | 250 ms | ประเมินกฎ, ทำการกระทำ |
| CM33 | `modbus` | ต่อจุด (ค่าเริ่ม 2 s) | อ่านจุด Modbus, ส่งคำสั่ง |
| CM33 | `settings` / `storage` | เมื่อค่าเปลี่ยน รวมไว้ 0.5 s | บันทึกค่าลง LittleFS ผ่าน XIP guard |
| CM33 | `ai_link` | เมื่อสั่ง, ตอนบูต | ส่งโมเดลให้ CM55, บันทึก/โหลดกลับ |
| CM55 | GFX task | ลูป timer ของ LVGL | LVGL, ทัช, CapSense, RGB matrix, SCCB ของกล้อง |
| CM55 | `radar`, `mic` | เฟรม | ระดับสำหรับ UI, หน้าต่างข้อมูลดิบสำหรับ Edge AI |
| CM55 | `vision` | เฟรมกล้อง | pre-process, NPU, decode/NMS |
| CM55 | `ai` | 0.5 s | สกัด feature + dense network ของทุกโมเดลที่โหลด |
| CM55 | `app_core` | คำสั่ง | ทำคำสั่งจาก CM33, เผยแพร่สถานะของ CM55 |
| CM55 | `xip_guard` | เมื่อถูกขอ | จอด CM55 ใน ITCM ระหว่าง CM33 เขียน flash |

## 3.6 ลำดับการบูต

1. CM33 secure บูต ตั้ง TrustZone แล้วเริ่มภาพ CM33 non-secure
2. CM33 non-secure ใน `main()`: แก้ P17.5 (อินพุต + pull-up) เป็นอย่างแรก, เปิด console, ล้างหน่วยความจำร่วม,
   mount ระบบไฟล์ (format เองบนบอร์ดใหม่ — ปลอดภัยเพราะ CM55 ยังไม่รัน), เริ่ม task ของเซนเซอร์ เครือข่าย เว็บ MQTT settings
   เวลา กฎ ai_link และ Modbus, โหลดค่าที่บันทึกจากเว็บกลับมา, เปิด XIP guard แล้วจึงปล่อย CM55
3. CM55 เปิดจอและ LVGL, I/O บนบอร์ดฐาน, เรดาร์และไมค์, AI engine และ task ของ Vision (กล้องยังปิดจนกด *Start*)
4. โมเดล AI ที่บันทึกไว้ถูกส่งจาก flash ไปยัง CM55 ภายในไม่กี่วินาทีหลังบูต

## 3.7 เริ่มอ่านโค้ดตรงไหน

เริ่มที่ `proj_cm33_ns/main.c` และ `proj_cm55/main.c` แล้วตามด้วย `shared/include/app_shared.h`
[คู่มือนักพัฒนา](13-developer-guide.md) อธิบายทุกโฟลเดอร์และวิธีต่อยอด
