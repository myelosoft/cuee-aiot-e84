# 19. การพัฒนาขั้นสูง: fork และต่อยอด

[สารบัญ](README.md) · [English](../en/19-advanced-development.md)

สำหรับนักพัฒนาระบบฝังตัวที่มีประสบการณ์และอยากนำ repo นี้ไปพัฒนาต่อเอง เช่น ทำแพลตฟอร์มวิจัย ทำต้นแบบผลิตภัณฑ์
port ไปบอร์ดอื่น หรือทำงานใน roadmap ควรอ่าน [คู่มือนักพัฒนา](13-developer-guide.md) และ [สถาปัตยกรรม](03-architecture.md)
ก่อน หน้านี้เพิ่มสิ่งที่ต้องรู้เพื่อแก้การออกแบบได้อย่างปลอดภัย

## 19.1 เริ่ม fork ให้ถูกวิธี

```bash
git clone https://github.com/<you>/cuee-aiot-e84.git
cd cuee-aiot-e84
git remote add upstream https://github.com/myelosoft/cuee-aiot-e84.git
git fetch upstream && git merge upstream/main      # ภายหลัง เมื่อต้องการดึงการแก้ไขจากต้นทาง
```

- **ทำให้ merge ง่าย** เพิ่มไฟล์ใหม่ดีกว่าแก้ไฟล์เดิม และใส่พฤติกรรมเสริมไว้หลังสวิตช์ตอน build แบบเดียวกับตัวเลือก `CUEE_*`
  ที่มีอยู่ (`VAR ?= default` และ `DEFINES += VAR=$(VAR)` ใน Makefile ของโปรเจกต์ ดูตัวอย่างใน `proj_cm55/Makefile`)
- **เปิด CI ไว้** `.github/workflows/host-tests.yml` รัน `tools/check_repo.py` และ host test ทุกครั้งที่ push ไปยัง fork ของคุณด้วย
- **ล็อกรุ่นเครื่องมือ** ModusToolbox 3.6 และ tag ของไลบรารีใน `proj_*/deps/*.mtb` คือชุดที่ใช้วัดผลบนบอร์ด
  ถ้าเปลี่ยนให้บันทึกใน changelog ของคุณ

## 19.2 ตั้งตัวตนให้ fork ของคุณ

เพื่อไม่ให้ผู้ใช้ broker และ Home Assistant สับสนระหว่างบอร์ดของคุณกับของโปรเจกต์นี้

| อะไร | อยู่ที่ไหน |
|---|---|
| ชื่อและเวอร์ชันเฟิร์มแวร์ | `APP_FW_NAME`, `APP_FW_VERSION` ใน `shared/include/app_shared.h` |
| แถบหัวจอ LCD (“by NKR ESID CUEE”) | `proj_cm55/app/ui.c` |
| title, header และ footer ของหน้าเว็บ | `proj_cm33_ns/web/dashboard.html` แล้วรัน `python3 tools/embed_web.py` |
| ชื่อและรหัสเครือข่าย setup | `WIFI_AP_SSID_PREFIX`, `WIFI_AP_PASSWORD` ใน `proj_cm33_ns/app_config.h` |
| client ID และ base topic ของ MQTT (`cuee/e84-…`) | `proj_cm33_ns/services/mqtt_client.c`, ค่าเริ่มต้นใน `app_config.h`, flow ของ Node-RED (`BASE` ใน `tools/node-red/gen_flows.py`), ตัวจำลอง `--base` |
| unique ID ของ Home Assistant (ขึ้นต้น `cuee`) | `mqtt_client.c` — ถ้าเปลี่ยน ระบบที่ติดตั้งไว้แล้วจะเห็นเป็น entity ใหม่ |
| โฟลเดอร์ค่าตั้ง `/cuee/` บน flash | `proj_cm33_ns/services/settings.c` — ถ้าเปลี่ยน ค่าที่เฟิร์มแวร์เดิมบันทึกไว้จะมองไม่เห็น |
| README, `CITATION.cff`, `NOTICE` | เพิ่มบรรทัดลิขสิทธิ์ของคุณใน `NOTICE` และคงของเดิมไว้ |

Apache-2.0 ข้อ 6 ไม่ได้ให้สิทธิ์ใช้ชื่อ: ให้อธิบาย fork ว่า “based on AIoT PSoC Edge E84 by NKR ESID CUEE” และอย่าทำให้เข้าใจว่า
ผู้พัฒนา ห้องปฏิบัติการวิจัย ESID หรือจุฬาลงกรณ์มหาวิทยาลัยเป็นผู้ทำหรือรับรอง ระบุไฟล์ที่คุณแก้ (ข้อ 4(b)) และคง `LICENSE`
กับ `NOTICE` ไว้ (ข้อ 4(a), 4(d))

## 19.3 กติกาที่ห้ามละเมิด

นี่คือการตัดสินใจที่โค้ดส่วนอื่นพึ่งพาอยู่ ถ้าละเมิดข้อใด อาการเสียมักเกิดเป็นครั้งคราวและหาสาเหตุยาก

1. **หนึ่งบล็อกร่วม หนึ่งผู้เขียน** ทุกบล็อกใน `app_shared_t` มีคอร์ผู้เขียนหนึ่งคอร์และ task ผู้เขียนหนึ่ง task เขียนด้วย
   `shm_publish()` (sequence lock) และอ่านด้วย `shm_read()` ซึ่งอาจคืน `false` ได้ — ให้ใช้สำเนาเดิมไปก่อน ถ้ามีผู้เขียนสองรายในบล็อกเดียว
   ข้อมูลจะเสียโดยไม่มี error ใด ๆ
2. **คำสั่งเป็น ring แบบผู้ผลิตรายเดียว** CM33 → CM55 ผ่าน `cmd_to_cm55()` (มี mutex คุม) และ CM55 ทำตามคำสั่งใน `switch`
   ของ `proj_cm55/app/app_core.c` ถ้าจะเพิ่ม ให้เพิ่ม ID ใน `app_cmd_id_t` (ต่ำกว่า 32 สำหรับ CM33, ตั้งแต่ 32 ขึ้นไปสำหรับ CM55)
   และเพิ่ม `case` การเพิ่ม ID ไม่เปลี่ยน layout แต่การแก้ struct ใด ๆ เปลี่ยน ต้องเพิ่ม `APP_SHARED_VERSION` และ flash ทั้งสองคอร์พร้อมกัน
3. **หน้าต่างหน่วยความจำร่วมตายตัว** SOCMEM 256 KB ที่ `0x262FC000` แบบ non-cacheable บน CM55: บัฟเฟอร์แลกเปลี่ยน AI
   (128 KB แรก), ภาพตัวอย่างของ Vision (ตั้งแต่ +128 KB) และบล็อก `app_shared_t` (32 KB สุดท้าย ตรวจขนาดตอน compile กับ
   `APP_SHARED_MAX_SIZE`) ข้อมูลก้อนใหญ่ให้มีพื้นที่ของตัวเอง ไม่ใส่ใน `app_shared_t`
4. **หนึ่งบัส หนึ่งเจ้าของ** ([สถาปัตยกรรม 3.3](03-architecture.md#33-การแบ่งบัส)) SCB5 ใช้จาก GFX task ของ CM55 เท่านั้น
   ถ้ามี task ที่สองใช้ด้วย สักวันบัส I2C จะค้าง
5. **เขียน flash ต้องจอด CM55** CM55 รันโค้ดจาก QSPI flash ตัวเดียวกับที่ CM33 ลบ ทุกการเขียนต้องผ่าน `storage_*`/`settings_*`
   และ XIP guard โค้ดที่ทำงานระหว่างจอดต้องอยู่ใน ITCM (ดู `proj_cm55/app/xip_guard_cm55.c`) และ guard จะปฏิเสธขณะ NPU
   กำลังอ่าน weight ([การจำค่าและเวลา 10.2](10-storage-and-time.md#102-ทำงานอย่างไร--xip-guard))
6. **ขาที่ใช้ร่วมกันมีเจ้าของได้ทีละราย** P17.5/P17.7 เป็นทั้งปุ่ม ขาคุมกล้อง และขาทิศทาง RS-485 ส่วนขาข้อมูลกล้องซ้อนกับ CAN
   และ mikroBUS ([ฮาร์ดแวร์ 2.4](02-hardware.md#24-ขาที่ใช้ร่วมกัน--อ่านก่อนต่ออะไรเพิ่ม)) การจัดเจ้าของขาอยู่ใน
   `proj_cm33_ns/drivers/board_io.c`
7. **ทุก API path เรียกได้จากสามทาง** คือ HTTP, MQTT `<base>/cmd/...` และการกระทำของกฎ อะไรที่เปลี่ยนค่าตั้งต้องอยู่ใน
   `local_only` ของ `api.c` ([Web API 12.3](12-web-api.md#123-ใครเรียกอะไรได้))

## 19.4 งบหน่วยความจำและเวลา

จากแผนที่หน่วยความจำของ BSP (`bsps/TARGET_KIT_PSE84_AI/config/GeneratedSource/cymem_*.h`)

| พื้นที่ | ขนาด | หมายเหตุ |
|---|---|---|
| image ของ CM33 NS ใน QSPI (`m33_nvm`) | 2 MB | |
| SRAM ของ CM33 NS (`m33_code` + `m33_data`) | 404 KB + 252 KB | FreeRTOS heap 90 KB (`proj_cm33_ns/FreeRTOSConfig.h`) |
| image ของ CM55 ใน QSPI (`m55_nvm`) รันแบบ XIP | 6 MB | โมเดล YOLO สองตัวใช้ไปราว 5.3 MB |
| ITCM / DTCM ของ CM55 (`m55_code` / `m55_data`) | 256 KB / 256 KB | วงรอขณะจอดและโค้ดที่ต้องเร็วอยู่ใน ITCM |
| SOCMEM ของ CM55 (`m55_data_secondary`) | 2.7 MB | tensor arena, บัฟเฟอร์กล้อง; FreeRTOS heap 128 KB |
| หน่วยความจำกราฟิก (`gfx_mem`) | 1.8 MB | frame buffer ของ LVGL |
| หน้าต่างร่วม (`m33_m55_shared`) | 256 KB | ดูกติกาข้อ 3 |
| volume ของ LittleFS ใน QSPI | 0x00C00000–0x04000000 | 208 บล็อก × 256 KB |

- ตรวจขนาดทุกครั้งที่แก้: ไฟล์ `.map` ในโฟลเดอร์ `proj_*/build/` หรือใช้ `arm-none-eabi-size` กับไฟล์ ELF ส่วนบรรทัด `[HB]`
  บน console บอก heap ที่เหลือขณะทำงาน
- ทั้งสองคอร์เปิดการตรวจ stack overflow ของ FreeRTOS (โหมด 2) ถ้า overflow จะพิมพ์ `FATAL: stack overflow in task '…'` แล้วหยุด
  ถ้า `malloc` ไม่สำเร็จจะพิมพ์ `WARN: malloc failed` และผู้เรียกจัดการค่า `NULL` เอง
- คาบเวลาและ priority ของ task อยู่ใน [สถาปัตยกรรม 3.5](03-architecture.md#35-task-หลัก) ถ้าจะ profile ใช้ DWT cycle counter ได้
  (XIP guard ใช้อยู่แล้ว)

## 19.5 การดีบัก

- **ดู serial console ก่อน** ทุกระบบย่อยพิมพ์บรรทัดที่มีป้าย (`[SENS]`, `[NET]`, `[FS]`, `[MB]`, `[HB]` …) ที่ 115200 baud
  ปัญหาส่วนใหญ่เห็นได้จากตรงนี้ก่อนต่อ debugger
- **แปล address เป็นบรรทัดโค้ด** เก็บไฟล์ ELF ของทุก build ที่ flash ไว้ (`make_release.sh` คัดลอกไว้ใน `elf/`) แล้วใช้
  `arm-none-eabi-addr2line -e proj_cm55.elf 0x…`
- **ดีบักบนชิป** ผ่าน KitProg3 ModusToolbox สร้าง launch configuration ของ IDE ให้แอปพลิเคชันได้ (target มาตรฐาน `make vscode` /
  `make eclipse`) แล้ว attach เข้า CM33 หรือ CM55 ตามต้องการ หลังรีเซ็ตด้วย debugger ไฟ backlight ของจอจะดับ
  เป็นข้อจำกัดเรื่อง cold start ที่รู้อยู่แล้ว ไม่ใช่ bug ของคุณ
- **`CONFIG=Debug`** build ด้วย `-Og` และทำให้ `configASSERT` หยุดการทำงานเมื่อเงื่อนไขไม่จริง ถ้า image ของ CM55 ล้น ให้ใช้คู่กับ
  `VISION_MODELS=det`
- **ตรวจตรรกะก่อน แล้วค่อยฮาร์ดแวร์** host test compile service ของ CM33 และ AI engine ของ CM55 พร้อม AddressSanitizer และ UBSan
  ให้จำลอง bug เชิงตรรกะที่นั่นด้วย mock ใหม่ใน `tests/host/mock/` ก่อนไปไล่บนบอร์ด

## 19.6 ไลบรารี patch และการอัปเกรดเครื่องมือ

- **รุ่นของไลบรารี** อยู่ใน `proj_*/deps/*.mtb` (`URL#tag#path`) เปลี่ยน tag หรือเพิ่มไฟล์ แล้วรัน `bash tools/setup.sh`
  (สคริปต์จะรัน `make getlibs` ให้ทั้งสามโปรเจกต์และใส่ patch ใหม่)
- **patch** ใน `patches/<library>/` เป็น unified diff เทียบกับ `mtb_shared/` พร้อม header บอกเหตุผล
  ([คู่มือนักพัฒนา 13.11](13-developer-guide.md#1311-patch-ของไลบรารี)) เมื่ออัปเกรดไลบรารี ให้ตรวจว่าแต่ละ patch ยังจำเป็นก่อนจะทิ้ง
  bug ของมาโคร I3C ใน [docs/upstream](../upstream/infineon-i3c-err-event.md) ยังอยู่ใน `mtb-dsl-pse8xxgp` release-v1.9.0
- **อัปเกรด ModusToolbox:** `CUEE_MTB_VERSION=x.y` เลือกเครื่องมือรุ่นอื่น GCC 14 ปฏิเสธ implicit declaration อยู่แล้ว
  compiler รุ่นใหม่อาจเพิ่ม warning ที่ต้องแก้
- **อัปเกรด LVGL:** เทียบ `proj_cm55/lv_conf.h` กับ template ใหม่ และตรวจรายการ `CY_IGNORE` ใน `proj_cm55/Makefile`

## 19.7 port ไปบอร์ดอื่น

| ย้ายได้ (ทดสอบบน PC อยู่แล้ว) | ผูกกับบอร์ด |
|---|---|
| `proj_cm33_ns/services/` (API, กฎ, ค่าตั้ง, ตรรกะ MQTT, โปรโตคอล Modbus, เวลา) | `bsps/` (ขา, สัญญาณนาฬิกา, แผนที่หน่วยความจำ, linker script) |
| หน้าเว็บและ AI Studio (`proj_cm33_ns/web/`) | `proj_cm33_ns/drivers/` (เซนเซอร์, เจ้าของขา, RS-485) |
| Edge AI engine (`proj_cm55/ai/`) | `proj_cm55/display/`, `io/`, `radar/`, `audio/`, `vision/camera/` |
| ขั้นก่อน/หลังประมวลผลของ Vision (`vision_pre.c`, `vision_post.c`) | รูปทรงของ LittleFS, address ของ XIP guard, address ของหน้าต่างร่วม |

ถ้าเป็นบอร์ด PSoC Edge รุ่นอื่น ให้เริ่มจาก BSP ของ Infineon สำหรับบอร์ดนั้น คงหรือปรับชื่อพื้นที่หน่วยความจำตามข้างบน ย้าย
`APP_SHARED_ADDR`, `AI_XBUF_ADDR` และ `VIS_PREVIEW_ADDR` ถ้าหน้าต่างร่วมย้าย แล้วเขียนแผนที่ขาใน `board_io.c` ใหม่
host test จะบอกได้เร็วว่าครึ่งที่ย้ายได้ยังทำงานถูกต้องหรือไม่

## 19.8 จุดเริ่มต้นของงานใน roadmap

ต่อไปนี้เป็นทิศทาง ไม่ใช่การออกแบบที่เสร็จแล้ว ควรเปิด issue คุยกันก่อนเริ่ม

- **Bluetooth LE** วิทยุบนบอร์ดเป็นชิป Wi-Fi และ Bluetooth ในตัวเดียว และ BSP กำหนดขา `CYBSP_BT_*` ไว้แล้ว ต้องใช้ไลบรารี
  Bluetooth stack ของ Infineon เลือกคอร์ที่ดูแล (CM33 คู่กับงานเครือข่าย) เผื่อ RAM ให้ stack และทดสอบการทำงานร่วมกับ Wi-Fi
  แดชบอร์ดแบบ Web Bluetooth นำ JSON จาก `api_state()` มาใช้ซ้ำได้
- **อัปเดตเฟิร์มแวร์ (OTA)** แผนที่หน่วยความจำมี image trailer ของแต่ละคอร์อยู่แล้ว และ `configs/` รวม image ตอน build
  การออกแบบ OTA ต้องดาวน์โหลดลง slot สำรองผ่าน XIP guard ตรวจลายเซ็น แล้วค่อยให้ boot chain สลับ — ทำตามเอกสาร boot และ update
  ของ PSoC Edge จาก Infineon
- **OPTIGA Trust M บน mikroBUS** ตรวจว่าสาย I2C ของ mikroBUS อยู่บนบัสไหนและคอร์ไหนเป็นเจ้าของ และระวังว่าขาข้อมูลกล้องซ้อนกับ
  mikroBUS ([Vision 5.5](05-vision.md#55-ขาและสวิตช์ของกล้อง)) ใช้เก็บกุญแจ TLS ผ่าน mbed TLS
- **USB HID** โหมด device (บอร์ดเป็นคีย์บอร์ด) และโหมด host (อ่านเครื่องสแกนบาร์โค้ด) ใช้ USB stack ต่างกัน ตัดสินใจก่อนว่าคอร์ไหน
  เป็นเจ้าของ USB
- **เซนเซอร์ I2C ภายนอก (เช่น BME280)** I2C บน header 3.3 V (SCB5) เป็นของ GFX task บน CM55 ให้เพิ่มไดรเวอร์ใน
  `proj_cm55/io/` แล้ว poll จาก task นั้น หรือย้ายเจ้าของบัสอย่างตั้งใจพร้อมเขียนเอกสาร

## 19.9 จากต้นแบบสู่ผลิตภัณฑ์

เฟิร์มแวร์นี้ออกแบบสำหรับการสอนและงานในแล็บ ก่อนนำอุปกรณ์ออกนอกแล็บ:

- [ ] เพิ่มการยืนยันตัวตนและ HTTPS ให้เว็บเซิร์ฟเวอร์ หรือปิดเว็บเมื่อใช้งานจริง
- [ ] ปกป้องรหัสที่เก็บไว้ (เข้ารหัส หรือเก็บกุญแจใน secure element) และตั้งรหัสเครือข่าย setup แยกต่ออุปกรณ์แทน `cuee1234`
- [ ] ใช้ TLS ที่ตรวจใบรับรอง และรหัส MQTT แยกต่ออุปกรณ์ ปิด *accept commands* ถ้าไม่ใช้
- [ ] เพิ่ม hardware watchdog — เฟิร์มแวร์ยังไม่ได้เปิดใช้ task ผู้ดูแลสามารถเฝ้า `cm33_heartbeat`/`cm55_heartbeat` ในบล็อกร่วมได้
- [ ] ตั้งค่า secure boot และล็อกพอร์ต debug
- [ ] เปลี่ยนโมเดล YOLO ที่เป็น AGPL-3.0 (หรือซื้อไลเซนส์) และตกลงเงื่อนไขของ Infineon เรื่องการแจกไฟล์ image
      ([Binary releases](../CREDITS.md#binary-releases))
- [ ] ออกแบบ OTA ที่ rollback ได้ก่อนส่งมอบเครื่องแรก
- [ ] ทำตามรายการตรวจบนบอร์ดใน [การทดสอบและสถานะ 14.4](14-testing-and-status.md#144-สิ่งที่ต้องตรวจบนบอร์ดต่อ)
      และทดสอบรันต่อเนื่องหลายวัน

## 19.10 ส่งกลับมาแบ่งปัน

การแก้ไขที่เล็กและตรงจุดส่งเป็น pull request มาที่ repo นี้ได้เลย ส่วนการแก้โค้ดของ Infineon หรือ TESAIoT ควรส่งไปที่ต้นทาง
([docs/upstream](../upstream/README.md)) ถ้าเผยแพร่ fork ของคุณ เปิด issue พร้อมลิงก์ไว้ด้วย สถาบันอื่นจะได้หาเจอ
