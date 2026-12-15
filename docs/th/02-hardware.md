# 2. ฮาร์ดแวร์

[สารบัญ](README.md) · [English](../en/02-hardware.md)

## 2.1 ชุดบอร์ด

**TESAIoT Development Kit** ประกอบด้วยสองบอร์ด

- **SoM KIT_PSE84_AI** — Infineon PSoC™ Edge E84 (Cortex-M33 secure + Cortex-M33 non-secure + Cortex-M55 พร้อม Helium,
  **NPU Arm Ethos-U55-128** ที่ 400 MHz), Wi-Fi/Bluetooth CYW55513, QSPI flash ภายนอก, IMU BMI270, แม่เหล็ก BMM350,
  ความดัน DPS368, อุณหภูมิ/ความชื้น SHT40, LED สองดวง และช่องต่อกล้อง DVP (กล้อง OV7675)
- **บอร์ดฐาน QWA309** — จอ MIPI-DSI 4.3" 800×480 พร้อมทัช FT5406, ลูกบิด 4 ตัว, ปุ่ม 2 ปุ่ม, ตัวควบคุม CapSense PSoC 4000T
  (2 ปุ่ม + slider), RGB LED matrix 16×8 (DFRobot DFR0522), เรดาร์ 60 GHz BGT60TR13C, ไมโครโฟน PDM, ตัวรับส่ง RS-485, CAN,
  mikroBUS และ header อื่น ๆ

## 2.2 อุปกรณ์ทุกตัวที่เฟิร์มแวร์ใช้

| อุปกรณ์ | ค่าที่ได้ | บัส / ที่อยู่ | คอร์ |
|---|---|---|---|
| BMI270 IMU | ความเร่ง m/s² (±8 g), ไจโร °/s (±2000), อุณหภูมิ, pitch/roll — 50 Hz | SCB0 I2C 0x68 | CM33 |
| BMM350 แม่เหล็ก | µT และทิศ; คาลิเบรต hard-iron อัตโนมัติ (หมุนบอร์ดครบรอบ) | I3C 0x15 (SETAASA) | CM33 |
| DPS368 | ความดัน hPa, อุณหภูมิ, ความสูงโดยประมาณ | SCB0 0x77 | CM33 |
| SHT40 | อุณหภูมิ °C, ความชื้น % | SCB0 0x44 | CM33 |
| ลูกบิด VR1–VR4 | 0–4095 = 0–1800 mV และเป็น % | Autonomous analog SAR ช่อง 5, 4, 6, 7 | CM33 |
| ปุ่ม SW5 / SW6 | กด / ปล่อย | P17.7 / P17.5 | CM33 |
| LED1 / LED2 (บน SoM) | ติด / ดับ / สลับ | P10.7 / P10.5 | CM33 |
| CapSense (PSoC 4000T) | BTN0, BTN1, slider (SW1–SW4 ถ้าเฟิร์มแวร์โปรโตคอล 0x0D/0x0E) | SCB5 0x08 — **ต้องเปิด SW12** | CM55 |
| RGB matrix DFR0522 | วาดพิกเซล, เติมสี, 4 โหมดตามเซนเซอร์ (Pots, Compass, Radar, Sound) | SCB5 0x10 — ไฟ 5 V ผ่าน **SW11** | CM55 |
| เรดาร์ BGT60TR13C | energy, motion, presence (200 เฟรม/วินาที); range profile ดิบสำหรับ Edge AI | SCB3 SPI | CM55 |
| ไมโครโฟน PDM | ระดับเสียง dBFS (RMS + peak); เสียงดิบ 16 kHz สำหรับ Edge AI | PDM ช่อง 3 | CM55 |
| จอ 4.3" + ทัช FT5406 | LVGL 9 software rendering, 800×480 | MIPI-DSI + SCB5 | CM55 |
| กล้อง OV7675 | QVGA 320×240 RGB565, 5 fps (วัดบนบอร์ด) เปิดเฉพาะตอนกด Start ของ Vision | DVP ที่ P16 + DMA, SCCB ที่ SCB5 0x21, PWDN P17.7 | CM55 |
| NPU Ethos-U55-128 | image classification และ object detection | — | CM55 |
| ตัวรับส่ง RS-485 (ISL3178) | Modbus RTU master, half duplex | SCB7 P13.1/P13.2, RE P17.5, DE P17.7 — **ต้องเปิด SW14** | CM33 |
| CYW55513 | Wi-Fi station + SoftAP | SDIO | CM33 |
| QSPI flash | โค้ด (execute-in-place) + LittleFS 52 MB | SMIF | ทั้งสอง (ดู[การจำค่า](10-storage-and-time.md)) |

## 2.3 สวิตช์

| สวิตช์ | ตั้งเป็น | ใช้สำหรับ |
|---|---|---|
| **SW11** | ON | ไฟ 5 V ของ RGB matrix |
| **SW12** | ON | ตัวควบคุม CapSense |
| **SW14** | ON | ต่อ P17.5 (RE) และ P17.7 (DE) เข้ากับตัวรับส่ง RS-485 — เปิดเฉพาะตอนใช้ Modbus |

สามตัวนี้คือสาเหตุอันดับหนึ่งของอาการ “RGB matrix / CapSense / Modbus ไม่ทำงาน”

## 2.4 ขาที่ใช้ร่วมกัน — อ่านก่อนต่ออะไรเพิ่ม

หลายฟังก์ชันบนบอร์ดฐานใช้ขาสองขานี้ร่วมกัน

| ขา | ปุ่ม | กล้อง | RS-485 (เมื่อ SW14 ON) |
|---|---|---|---|
| **P17.5** | SW6 | RESET | RE (เปิดตัวรับ, active low) |
| **P17.7** | SW5 | PWDN | DE (เปิดตัวส่ง) |

เฟิร์มแวร์จัดการอย่างไร

- **ตอนบูต** BSP ขับ P17.5 เป็นเอาต์พุต **high** แต่ปุ่ม SW6 ต่อขานี้ลงกราวด์ตรง ๆ เฟิร์มแวร์จึงตั้ง P17.5 เป็นอินพุต pull-up
  ทันทีหลัง `cybsp_init()` (บรรทัดแรก ๆ ของ `main()`)
- **ระหว่างกล้องทำงาน** CM33 ขับ P17.7 เป็น low เพื่อเปิดกล้อง ค่า SW5 จึงเป็น 0 เสมอ และ **การกด SW6 จะรีเซ็ตกล้อง**
  (ภาพหยุด กด Stop แล้ว Start ใหม่) หลังกด Stop ทั้งสองขากลับเป็นอินพุต pull-up
- **ระหว่างเปิด Modbus** P17.5/P17.7 เป็นของไดรเวอร์ RS-485 ปุ่ม SW5/SW6 อ่านเป็น “ไม่กด” และเฟิร์มแวร์จะไม่ยอมเปิดกล้อง
  (เว็บและจอแจ้งเหตุผล) ปิด Modbus ก่อนถ้าจะใช้กล้อง
- ขาข้อมูลกล้อง **P16.x** ซ้อนกับ CAN (P16.2/P16.3) และ mikroBUS เฟิร์มแวร์นี้ไม่ใช้ CAN อย่าเสียบอุปกรณ์ที่ขับขาเหล่านี้ระหว่างใช้กล้อง

ข้อมูลขาจากเอกสาร J7 ของ TESAIoT

## 2.5 ไฟเลี้ยง, USB และ serial

- ใช้ช่อง USB-C **KitProg3** สำหรับ flash และ serial console (115200 8N1)
- หลัง flash ให้ถอดไฟแล้วเสียบใหม่ (cold start) เพื่อให้ backlight ของจอติด
- อย่า attach debugger ขณะบอร์ดทำงาน ใช้บรรทัด `[HB]` บน serial แทน

## 2.6 ที่เฟิร์มแวร์นี้ยังไม่ใช้

ลำโพง / audio codec, OPTIGA™ Trust M, USB host และ device, CAN, Bluetooth LE, อุปกรณ์ mikroBUS, deep sleep
ดู [roadmap ใน README](../../README.th.md#roadmap)
