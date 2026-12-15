# 13. คู่มือนักพัฒนา

[สารบัญ](README.md) · [English](../en/13-developer-guide.md)

จะนำเฟิร์มแวร์ไปต่อยอดใน fork ของตัวเอง? อ่านต่อที่ [การพัฒนาขั้นสูง](19-advanced-development.md)

## 13.1 โครงสร้างโปรเจกต์

```
cuee-aiot-e84/
├─ Makefile, common.mk, common_app.mk   build สามคอร์ (ModusToolbox 3.6)
├─ bsps/TARGET_KIT_PSE84_AI/            BSP: การตั้งขาบอร์ดฐานของ TESAIoT + linker script ของ Infineon
├─ configs/boot_with_extended_boot.json  รวม hex สามคอร์
├─ patches/                              แก้ไลบรารีที่ดาวน์โหลดมา (tools/apply_patches.sh ใส่ให้)
├─ shared/include/
│   ├─ app_shared.h                      สัญญาหน่วยความจำร่วม CM33 ↔ CM55 (แก้แล้วต้องเพิ่ม APP_SHARED_VERSION)
│   └─ xip_guard.h                       ขั้นตอนจอด CM55 ระหว่างเขียน flash
├─ proj_cm33_s/                          secure boot (ของมาตรฐาน)
├─ proj_cm33_ns/
│   ├─ main.c, app_config.h              เริ่มระบบ; ค่าเริ่มต้นที่ตั้งใจให้แก้
│   ├─ drivers/                          i2c_bus, sensors_i2c (BMI270/DPS368/SHT40), sensor_bmm350 (I3C),
│   │                                    board_io (ลูกบิด ปุ่ม LED เจ้าของขา), rs485, console
│   ├─ services/                         sensor_hub, net_manager, web_server, api (JSON API ใช้ร่วมกับ MQTT),
│   │                                    mqtt_client, mqtt_ca_bundle, cmd_router, web_page.c (สร้างอัตโนมัติ),
│   │                                    storage (LittleFS + XIP guard), settings, time_sync, rules,
│   │                                    ai_link, modbus, mb_proto
│   ├─ third_party/littlefs/              LittleFS v2.11.2 (BSD-3, ไม่ได้แก้)
│   └─ web/                              dashboard.html, ai_core.js, ai_studio.js, modbus_ui.js ← แก้หน้าเว็บที่นี่
├─ proj_cm55/
│   ├─ main.c, lv_conf.h
│   ├─ display/                          GFXSS + MIPI-DSI + LVGL port + ทัช
│   ├─ io/                               I2C ของ header SCB5: CapSense, RGB matrix
│   ├─ radar/                            BGT60TR13C, ค่ารีจิสเตอร์, SPI platform แบบจำกัดเวลารอ
│   ├─ audio/                            ไมโครโฟน PDM
│   ├─ vision/                           task กล้อง + NPU, vision_pre (ย่อภาพ + quantize), vision_post (YOLO decode, NMS, top-k)
│   │   ├─ camera/                       ไดรเวอร์ OV7675 DVP (Infineon + ปรับภาพโดย TESAIoT)
│   │   └─ models/                       model_det.c, model_cls.c (+ รายงาน .json) — สร้างด้วย pt2fw.py
│   ├─ ai/                               ai_dsp (feature), ai_model (รูปแบบ .cai + inference), ai_engine (task, ring, capture)
│   └─ app/                              app_core (คำสั่ง, เผยแพร่ข้อมูล), ui (หน้าจอ LVGL), xip_guard_cm55 (ITCM), fonts/
├─ tools/                                setup.sh, apply_patches.sh, embed_web.py, dashboard_mock_server.py,
│                                        mqtt_board_sim.py, make_release.sh, ai/, vision/, node-red/
├─ tests/host/                           ชุดทดสอบบน PC (run.sh), mock, ทดสอบ AI parity
└─ docs/                                 คู่มือนี้ (en, th), ภาพ, เครดิต, บันทึกการส่งกลับต้นทาง
```

### เวอร์ชันไลบรารี (จาก `deps/*.mtb`)

| คอร์ | ไลบรารี | เวอร์ชัน |
|---|---|---|
| CM33 | FreeRTOS | 10.6.202 |
| CM33 | wifi-core-freertos-lwip-mbedtls | 3.1.1 |
| CM33 | mqtt | 4.7.0 |
| CM33 | serial-memory | 3.1.0 |
| CM33 | retarget-io | 1.8.1 |
| CM55 | FreeRTOS | 10.6.202 |
| CM55 | LVGL | 9.5.0 |
| CM55 | ml-middleware, ml-tflite-micro | 3.1.0 |
| CM55 | sensor-xensiv-bgt60trxx | 2.0.0 |
| CM55 | display-dsi-waveshare-4-3-lcd, touch-ctp-ft5406 | 1.0.0 |

device support: `mtb-dsl-pse8xxgp` release-v1.2.0 (ผ่าน BSP)

## 13.2 กติกาหลัก

1. **หนึ่งบัส หนึ่งเจ้าของ** หาบัสก่อน แล้ววางไดรเวอร์บนคอร์ที่เป็นเจ้าของ ([สถาปัตยกรรม](03-architecture.md#33-การแบ่งบัส))
   SCB5 ใช้จาก GFX task ของ CM55 เท่านั้น
2. **หน่วยความจำร่วมคือสัญญา** แก้โครงสร้างใน `app_shared.h` เมื่อไรต้องเพิ่ม `APP_SHARED_VERSION`
   และต้อง build แล้ว flash ทั้งสองคอร์พร้อมกัน
3. **build ต้องไม่มี warning** `-Wall -Wextra` ไม่มี warning ในโค้ดของโปรเจกต์ · GCC 14 (ModusToolbox 3.6)
   ถือ implicit function declaration เป็น error — ประกาศฟังก์ชันใน header เสมอ
4. **ห้ามใช้ `%f`** ใน `printf`/`snprintf` (newlib-nano) ใช้ `modbus_fmt_num()` หรือจัดรูปแบบเป็นจำนวนเต็ม
5. **ข้อความต้องปลอดภัยกับ UTF-8** ห้ามตัดสตริงกลางตัวอักษรหลายไบต์ (ภาษาไทย) ใช้ฟังก์ชันแบบ `utf8_cut` ที่มีอยู่เมื่อต้องตัด
6. **การเขียน flash ผ่าน `storage_*` / `settings_*`** เท่านั้น และเรียกจาก task ที่ priority ต่ำ
7. **อะไรที่ผู้ใช้ตั้งค่าได้** ควรตั้งได้จากหน้าเว็บ บันทึกด้วย `settings_put()` โหลดกลับใน `api_load_saved()`
   และมีเอกสารทั้งสองภาษา

## 13.3 แก้หน้าเว็บ

หน้าเว็บอยู่ใน `proj_cm33_ns/web/` (`dashboard.html` + `ai_core.js`, `ai_studio.js`, `modbus_ui.js`) build **ไม่ได้**
สร้างใหม่ให้เอง

```bash
python3 tools/dashboard_mock_server.py   # พัฒนาที่ http://127.0.0.1:8765/
python3 tools/embed_web.py                                               # รวม JS, gzip → services/web_page.c
make build && make program
```

commit ทั้งไฟล์ต้นฉบับและ `web_page.c` ที่สร้างใหม่

## 13.4 เพิ่มตัวแปรหรือการกระทำของกฎ

ใน `proj_cm33_ns/services/rules.c`

- **ตัวแปร:** เพิ่ม enum และแถวใน `k_vars[]` (ชื่อ, ป้าย, หน่วย, ชนิด) แล้วคืนค่าใน `var_get()` หน้าเว็บอ่านรายการจาก `/api/rules` เอง
  ไม่ต้องแก้ HTML
- **การกระทำ:** เพิ่มชื่อใน `k_acts[]` และ case ใน `run_action()` ที่เรียก path ของ API เพิ่ม dropdown ในหน้าเว็บเฉพาะเมื่ออาร์กิวเมนต์ต้องใช้
- เพิ่มการทดสอบใน `tests/host/test_phase1.c`

## 13.5 เพิ่มเซนเซอร์

1. เขียนไดรเวอร์ใน `proj_cm33_ns/drivers/` (บัสของ CM33) หรือ `proj_cm55/io/` (SCB5)
2. เพิ่มฟิลด์ในบล็อกที่เหมาะใน `app_shared.h` แล้วเพิ่ม `APP_SHARED_VERSION`
3. อ่านค่าใน `sensor_hub.c` (CM33) หรือ `app_core.c` (CM55)
4. แสดงใน `api.c` → `api_state()` และ `api_telemetry()` (ขึ้น MQTT ด้วย), ใน `dashboard.html` และ `ui.c` ถ้าควรอยู่บนจอ
   พิจารณาเพิ่มเป็นตัวแปรของกฎและ entity ของ Home Assistant

## 13.6 เพิ่ม endpoint ของ API

เพิ่มใน `dispatch()` ของ `proj_cm33_ns/services/api.c` จะใช้ได้ทั้ง HTTP และ MQTT `<base>/cmd/...` ทันที
ถ้าเป็นการตั้งค่า ให้เพิ่ม prefix ใน `local_only` เพื่อไม่ให้ MQTT และกฎเรียกได้

## 13.7 feature และโมเดลของ Edge AI

feature มีสามที่ — `proj_cm55/ai/ai_dsp.c`, `proj_cm33_ns/web/ai_core.js`, `tools/ai/cuee_ai.py` แก้ให้ครบทั้งสาม
แล้วรัน `python3 tests/host/ai_parity.py` · รูปแบบโมเดลอยู่ใน `proj_cm55/ai/ai_model.h` ถ้าแก้ header ให้เพิ่มเลขเวอร์ชัน

## 13.8 ข้อมูลดิบสำหรับ ML ของตัวเอง

บน CM55 มี `radar_latest_chirp()` (128 ตัวอย่างต่อเฟรม) และ `mic_latest_frame()` (1024 ตัวอย่างที่ 16 kHz)
โมเดลใช้ NPU ตัวเดียวกันผ่าน `mtb_ml_model_*` ได้ — ระวังงบ flash ของ CM55 ([Vision](05-vision.md#54-ใช้โมเดลของตัวเอง))

## 13.9 การทดสอบ

```bash
bash tests/host/run.sh          # Linux, macOS, WSL; ต้องมี gcc; ส่วน AI parity ต้องมี python3 + numpy + node
NO_SAN=1 bash tests/host/run.sh # ไม่ใช้ AddressSanitizer/UBSan (เช่น clang บน macOS ที่ไม่มี sanitizer)
python3 tests/host/ai_parity.py # feature และ inference ของ C เทียบ JS เทียบ Python
```

ชุดทดสอบคอมไพล์ service ของ CM33 (API, กฎ, settings, เวลา, command router, AI link, Modbus กับบัส RS-485 จำลอง)
และ AI engine ของ CM55 กับ mock พร้อม AddressSanitizer และ UBSan และรันใน GitHub Actions ทุกครั้งที่ push
(`.github/workflows/host-tests.yml`) พฤติกรรมใหม่ควรมีการทดสอบเพิ่มด้วย

## 13.10 ออก release

1. แก้ `APP_FW_VERSION` ใน `shared/include/app_shared.h` (และ `APP_SHARED_VERSION` ถ้าโครงสร้างเปลี่ยน)
2. เพิ่มรายการใน `CHANGELOG.md` ระบุว่าอะไรยืนยันบนบอร์ดแล้ว อะไรทดสอบบน PC
3. `bash tests/host/run.sh` แล้ว build และ flash บนบอร์ดจริง
4. สร้าง tag `v<เวอร์ชัน>` และเผยแพร่ GitHub release (ซอร์ส) แนบ `dist/cuee-e84-v<เวอร์ชัน>.zip` จาก
   `./tools/make_release.sh` หลังอ่าน [Binary releases](../CREDITS.md#binary-releases) แล้วเท่านั้น

## 13.11 patch ของไลบรารี

`patches/<ไลบรารี>/*.patch` ถูกใส่ใน `mtb_shared/` โดย `tools/apply_patches.sh` (`setup.sh` เรียกให้) patch ที่ใส่แล้วจะถูกข้าม
patch ปัจจุบัน (จาก TESAIoT SDK, Apache-2.0): จำกัดเวลารอ GPU และล้าง interrupt flag แบบ atomic ใน `mtb-dsl-pse8xxgp`;
DHCP ของ SoftAP เลิกประกาศ DNS server (`lwip-network-interface-integration`)
