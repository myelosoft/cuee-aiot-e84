# 14. การทดสอบและสถานะ

[สารบัญ](README.md) · [English](../en/14-testing-and-status.md)

เราแยกสิ่งที่ **ยืนยันบนบอร์ดจริง** ออกจากสิ่งที่ **ทดสอบบน PC** (ชุดทดสอบ, mock, ตัวจำลอง, หน้าเว็บจริงใน Chrome กับ mock API,
LVGL เรนเดอร์บน PC) ช่วยรายงานผลจากบอร์ดของคุณใน issue — ผลเหล่านั้นจะย้ายฟีเจอร์จากคอลัมน์ขวาไปซ้าย

## 14.1 สรุปตามฟีเจอร์

| ฟีเจอร์ | เวอร์ชัน | ยืนยันบนบอร์ด | ทดสอบบน PC |
|---|---|---|---|
| build + flash สามคอร์ (MTB 3.6, Windows, modus-shell) | 1.0+ | ✅ | ✅ |
| จอ LCD + ทัช หกหน้า | 1.0+ | ✅ | ✅ |
| เซนเซอร์ทุกตัวรวมเข็มทิศ BMM350 (หลังแก้ mask error ของ I3C) | 1.0+ | ✅ | — |
| Vision: กล้อง 5 fps, NPU detection 62 ms, 5.2 inference/s | 1.0+ | ✅ (ยังมีเส้นสี) | ✅ pre/post ตรงกับ Python ทุกบิต |
| เว็บแดชบอร์ด | 1.0+ | ✅ | ✅ |
| Wi-Fi station + SoftAP | 1.0+ | ✅ | — |
| MQTT, TLS, คำสั่ง, Home Assistant | 1.2.0 | 🔄 | ✅ |
| LittleFS + XIP guard, การจำค่า | 1.3.0 | 🔄 | ✅ |
| นาฬิกา NTP | 1.3.0 | 🔄 | ✅ |
| กฎอัตโนมัติ | 1.3.0 | 🔄 | ✅ |
| ภาษาไทยบนจอ | 1.3.0 | 🔄 | ✅ (LVGL 9.5 บน PC) |
| Node-RED flow pack + ตัวจำลอง | 1.3.0 | — | ✅ (Node-RED 5.0.10) |
| Edge AI (AI Studio), IMU 50 Hz, หน้าเว็บ gzip | 1.4.0 | 🔄 | ✅ |
| Modbus RTU / RS-485 | 1.5.0 | 🔄 | ✅ |

✅ ผ่าน · 🔄 รอรันบนบอร์ด · — ไม่เกี่ยว

## 14.2 วัดบนบอร์ด (ธันวาคม 2026, ModusToolbox 3.6 บน Windows)

- build + flash สามคอร์ (หลังแก้ config ของ mbed TLS) ด้วย `tools/setup.sh`, `make build`, `make program`
- จอ LCD + ทัช, หน้า Vision พร้อมกล้อง: classification และ detection ทำงาน, NPU 62 ms (detection), 5.2 inference/s, กล้อง 5 fps
- เซนเซอร์ทุกตัวรวมเข็มทิศ BMM350
- ภาพกล้องยังมีเส้นสีแนวนอนบางบรรทัด แต่ classification และ detection ใช้งานได้

## 14.3 ทดสอบบน PC

- **ชุดทดสอบ** (`bash tests/host/run.sh`, AddressSanitizer + UBSan): 235 การตรวจสำหรับ service ของ CM33 และ 17 สำหรับ
  AI engine ของ CM55 บวก AI parity — การ encode/decode form รวมภาษาไทย, กฎ (แยกบรรทัด, ข้อผิดพลาด 10 แบบพร้อมเลขบรรทัด,
  hold/cool/WHEN IT ENDS, AND, `{ตัวแปร}`, เซนเซอร์หาย, JSON), การตัดข้อความ UTF-8, settings (หน่วงรวม, ลองใหม่, เขียนทับ, ลบ),
  โซนเวลา, โหลดกลับหลังรีบูต, สิทธิ์ของ MQTT/กฎ, AI link และ API, Modbus (เฟรมตรงกับคู่มือ XY-MD02, CRC/exception/ความยาวผิด,
  ถอดค่าทุกชนิด, บัสจำลองที่มี noise และไม่มี echo, request/write/broadcast/FC16, scan, การจำค่า, JSON กรณีหนักสุด 4 KB)
- **MQTT** กับไลบรารีจำลอง: ค่าตอน connect (client id, will, user/password, SNI, CA), publish ทุกแบบเป็น JSON ถูกต้อง,
  คำสั่ง 16 แบบรวมกรณีผิด/ยาวเกิน/ถูกห้าม, entity ของ Home Assistant และการลบ
- **Edge AI:** feature ใน C, JavaScript และ Python ตรงกัน (ต่างไม่เกิน 0.04 ของค่าที่ยอมได้); โมเดลที่เทรนด้วยโค้ดของเบราว์เซอร์
  ให้ความน่าจะเป็นบนโค้ดของบอร์ดต่างกัน < 0.000002; ข้อมูลสังเคราะห์ (ไม่ใช่ข้อมูลจริงจากเซนเซอร์) ทายถูก 22/22; ตรวจ engine
  (ring, capture, timeout, โหลด/ปฏิเสธโมเดล, threshold); AI Studio ใน Chrome กับ mock ครบทุกขั้น
  (อัด 3 แหล่ง → เทรน → deploy → ผลสด → export → เปิดหน้าใหม่)
- **Vision:** `vision_pre.c` ให้อินพุต int8 ตรงกับ Python ทุกไบต์; decode/NMS/top-k ภาษา C ตรงกับ numpy;
  Vela รายงาน op 100 % อยู่บน NPU ทั้งสองโมเดล
- **cross-build** ด้วย `arm-none-eabi-gcc` และไลบรารีตาม `deps/` link กับ linker script ของ BSP: flash ของ CM55 เหลือ ~112 KB
  เมื่อมีสองโมเดล ฟังก์ชันจอดของ XIP guard อยู่ใน ITCM และไม่เรียกโค้ดนอก ITCM (ตรวจจาก disassembly) และ `app_shared_t`
  มี layout ตรงกันทั้งสองคอร์
- **หน้าเว็บ** ใน Chrome กับ `tools/dashboard_mock_server.py`; **Node-RED** 5.0.10 + Dashboard 2.0 v1.39.0 กับ broker
  ในเครื่องและตัวจำลอง; **จอ LCD** เรนเดอร์ด้วย LVGL 9.5 บน PC (ภาพในเอกสารนี้)

## 14.4 สิ่งที่ต้องตรวจบนบอร์ดต่อ

1. ค่าที่อาจต้องจูน: `PRESENCE_THRESHOLD` (radar.c), เกนไมค์ (`CY_PDM_PCM_SEL_GAIN_5DB`), แกน pitch/roll ตามการวางบอร์ด
2. Wi-Fi AP+STA: เครือข่าย setup ดับระหว่าง join และตามช่องของเราเตอร์เมื่อเปิดซ้ำ
3. MQTT แบบ TLS: heap ระหว่าง handshake (ต้องการ ~40–50 KB) — ดู `heap_free` ในบรรทัด `[HB]`
4. flash: บรรทัด `[FS] ...` ตอนบูต ครั้งแรกบนบอร์ดใหม่จะ format เอง (ไม่กี่วินาที) ถ้าเห็น `[FS] unavailable: ...`
   หรือจอค้างตอนบันทึก ให้รายงาน
5. NTP: บรรทัด `[NTP] time ...` ไม่กี่วินาทีหลังต่อเน็ต
6. Edge AI: เวลาคำนวณ (`infer_us` ใน `/api/ai` ประเมินว่าต่ำกว่า 5 ms สำหรับเสียง), ทิศของแกน IMU, ระยะของเรดาร์ในกราฟ
   — ข้อมูลที่อัดจริงจะยากกว่าข้อมูลสังเคราะห์ที่ใช้ทดสอบ
7. Modbus: *echo ok* เมื่อ SW14 ON, ค่า XY-MD02 ตรงกับจอของมัน (ได้ exception 2 → ลองที่อยู่ 0/1), จังหวะปล่อย DE หลังไบต์สุดท้าย

## 14.5 รายงานผลจากบอร์ดอย่างไร

เปิด issue ด้วยแบบฟอร์ม *Board test report*: เวอร์ชันเฟิร์มแวร์, สิ่งที่ทดสอบ, serial log ตั้งแต่บูต และภาพถ่าย/ภาพหน้าจอถ้ามี

## 14.6 ข้อจำกัดที่รู้อยู่

- **การเขียน flash** หยุด CM55 ชั่วครู่ (จอนิ่ง < 1 s ระหว่างลบ block) และรอถ้า NPU กำลังทำงาน — ไม่เหมาะกับ log ถี่ ๆ
  ให้ส่งข้อมูลออกไปเก็บผ่าน MQTT/Node-RED แทน
- **หน้าเว็บ** ไม่มีการล็อกอินและไม่มี HTTPS — สำหรับเครือข่ายแล็บ/ห้องเรียน
- **BMM350** ใช้ sensitivity ค่ากลาง (ไม่ชดเชยด้วย OTP): ทิศถูกต้อง แต่ค่า µT สัมบูรณ์เป็นค่าประมาณ
- **ยังไม่ใช้:** ลำโพง/audio codec, OPTIGA™ Trust M, USB host/device, CAN (ขาชนกับกล้อง), Bluetooth LE, deep sleep
- **Vision:** ยังมีเส้นสีแนวนอนบางบรรทัด (`CUEE_CAM_CLKRC=0x09` ช่วยได้แลกกับ fps ครึ่งหนึ่ง ทางแก้ถาวรคือให้ DMA re-arm
  ด้วย descriptor chain แทน interrupt) กล้องที่ QVGA 320×240 (ขยาย 1.5 เท่าบนจอ) ภาพบนเว็บ 160×120 ราว 5 fps
  ยังบันทึก/ส่งภาพขึ้นคลาวด์ไม่ได้ เปลี่ยนโมเดลได้ตอน build เท่านั้น
- **ไม่มี deep sleep** (ไม่ได้ส่ง LPTimer ให้ FreeRTOS tickless idle) — เลือกความเรียบง่ายก่อน
- **MQTT:** 3.1.1 บน TCP/TLS เท่านั้น (ไม่มี WebSocket, MQTT 5, client certificate); telemetry ส่งแบบ QoS 0
- **Modbus:** master เท่านั้น, RTU เท่านั้น, ใช้พร้อมกล้องไม่ได้, 1 คำขอต่อจุด, ค่าไม่แสดงบนจอ
- **Edge AI:** dense network ขนาดเล็กบน CPU ของ CM55 (ไม่ใช่ CNN, ไม่ใช่ keyword spotting); หนึ่งโมเดลต่อแหล่ง;
  dataset อยู่ในเบราว์เซอร์; ระหว่าง *Record* เว็บตอบคำขออื่นช้าลง 1–2 s
- **กฎ:** 2 เงื่อนไขแบบ AND ต่อกฎ ไม่มี OR; SNTP ไม่ตรวจลายเซ็นของเวลา
- **รหัสผ่าน:** Wi-Fi/MQTT เก็บบน flash แบบไม่เข้ารหัส (เหมือนเราเตอร์ทั่วไป) — ใครถือบอร์ดและอ่าน flash ได้ก็อ่านได้
