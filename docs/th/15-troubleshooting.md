# 15. แก้ปัญหา

[สารบัญ](README.md) · [English](../en/15-troubleshooting.md)

เริ่มที่ serial console (115200 8N1 ที่พอร์ต KitProg3) บรรทัด `[HB]` ทุก 10 วินาทีและบรรทัดที่มีคำนำหน้ามักบอกปัญหาได้เลย

## 15.1 build และ flash

| อาการ | ทางแก้ |
|---|---|
| modus-shell: `No such file or directory` กับ `C:\...` หรือ `/c/...` | ใน modus-shell ใช้ `/cygdrive/c/...` |
| `ModusToolbox tools_3.6 not found` | ติดตั้ง ModusToolbox 3.6 หรือส่ง `CUEE_MTB_VERSION=` |
| build หา `mtb_shared/...` หรือไลบรารีไม่เจอ | รัน `bash tools/setup.sh`; ถ้า workspace ไม่ใช่โฟลเดอร์แม่ ให้ส่ง `CUEE_WORKSPACE=` |
| หา `cy_mqtt_api.h` / `mtb_serial_memory.h` ไม่เจอ | release ใหม่เพิ่มไลบรารี: รัน `bash tools/setup.sh` |
| CM33_NS: `MBEDTLS_PLATFORM_TIME_ALT defined, but not all prerequisites` | ใช้ v1.2.0 ขึ้นไป (Makefile บังคับ config เต็มของ mbed TLS และไม่ให้ config ตัวอย่างใน `wifi-core-.../configs` มาบัง) |
| CM33_NS: error implicit declaration กับ GCC 14 | ใช้ release ล่าสุด และในโค้ดของคุณให้ประกาศทุกฟังก์ชันใน header |
| CM55: `region m55_nvm overflowed` | โมเดลรวมเกิน 6 MB: `make build VISION_MODELS=det` (หรือ `cls`) |
| `make program` หาบอร์ดไม่เจอ | ใช้ช่อง USB KitProg3 และอัปเดต KitProg3 ด้วย `fw-loader --update-kp3` ([เริ่มต้นใช้งาน](01-getting-started.md#ถ้า-make-program-หาบอร์ดไม่เจอ)) |
| จอดำหลัง flash | ถอด USB รอ 10 วินาที แล้วเสียบใหม่ (backlight ต้องการ cold start) |
| บอร์ดค้างตอนต่อ debugger | อย่า attach ขณะบอร์ดรัน ใช้บรรทัด `[HB]` แทน |
| flash ด้วย `openocd` ไม่ผ่าน | อย่าใช้ตรง ๆ เพราะภาพข้ามไป QSPI ภายนอก ใช้ `make program` |

## 15.2 เซนเซอร์และ I/O ของบอร์ด

| อาการ | ทางแก้ |
|---|---|
| `[SENS] I2C 1.8V bus: (nothing answered)` | บัส SCB0 ค้าง: ถอดไฟแล้วเสียบใหม่ |
| Compass X/Y/Z เป็น `--` | ดูบรรทัด `[BMM350] ...`: `FAIL: chip ID=...` บอก status (`st`) และ event (`ev`) ของ I3C ครั้งสุดท้าย; `ev=0xFFFFFFFF` = timeout ไม่มี interrupt |
| CapSense ไม่ตอบ | เปิด **SW12** แล้วรีสตาร์ท |
| RGB matrix ไม่ติด | เปิด **SW11** (ไฟ 5 V ของ matrix) |
| SW5 เป็น 0 ตลอด | กล้องกำลังทำงาน (P17.7 เปิดไฟกล้อง) หรือเปิด Modbus อยู่ |

## 15.3 Wi-Fi

| อาการ | ทางแก้ |
|---|---|
| ไม่เห็นเราเตอร์ช่อง 12–13 | build ด้วย `CUEE_WIFI_COUNTRY=WHD_COUNTRY_THAILAND` |
| มือถือหลุดจากเครือข่าย setup ระหว่าง join | ปกติ: วิทยุตัวเดียว ช่องเดียว ถ้า join ไม่สำเร็จจะกลับมาเอง |
| Wi-Fi หายหลังรีสตาร์ท | บันทึกเฉพาะเมื่อ join **สำเร็จ**; ดู `[CFG] save ... failed` |

## 15.4 Vision

| อาการ | ทางแก้ |
|---|---|
| “OV7675 not answering on I2C 0x21” | สาย/การเสียบกล้อง, สวิตช์ของบอร์ดตามคู่มือ, หรือ SW6 ถูกกดค้าง (= รีเซ็ตกล้อง) |
| “camera found but no frames arrive” | สาย DVP หลวม หรือมีอุปกรณ์อื่นขับขา P16 (CAN/mikroBUS) |
| เส้นสีแนวนอน | ปัญหาที่รู้อยู่ ลอง `CUEE_CAM_CLKRC=0x09` ([Vision](05-vision.md#เส้นสีแนวนอน-ปัญหาที่รู้อยู่)) |
| สีเพี้ยน / ภาพกลับด้าน | *R⇄B*, *Bytes*, *Mirror*, *Flip* |
| “model does not fit the tensor arena” | โมเดลใหญ่เกิน heap: ลด `--imgsz` ใน `pt2fw.py` |
| “Modbus/RS-485 uses the camera’s P17.5/P17.7” | ปิด Modbus ก่อน (ขาร่วม) |

## 15.5 MQTT

| อาการ | ทางแก้ |
|---|---|
| ค้างที่ `waiting for Wi-Fi` | บอร์ดยังไม่ได้ต่อเราเตอร์ (MQTT ไม่ทำงานในโหมด setup) |
| `[MQTT] DNS: broker host not found` | พิมพ์ host ผิด หรือเราเตอร์ไม่ให้ DNS — ลองใช้ IP |
| `[MQTT] no answer / refused` (plain) | port ผิด; broker ไม่รับจาก LAN (Mosquitto 2.x ต้องมี `listener 1883` + `allow_anonymous true`); ไฟร์วอลล์ของ PC; user/password ผิด |
| `[MQTT] TLS or login failed` | ไม่ใช่พอร์ต TLS; CA ของ broker ไม่ได้ฝังไว้ (อัปโหลด CA หรือลอง *TLS (no verify)* เพื่อแยกปัญหา); user/password ผิด; heap ไม่พอ |
| หลุดบ่อยบน broker สาธารณะ | client id ชนกับคนอื่น — ตั้ง *client id* เอง |

## 15.6 การจำค่าและเวลา

| อาการ | ทางแก้ |
|---|---|
| `[FS] unavailable: mount error ... (not formatted)` | อ่าน volume ไม่ได้และไม่ปลอดภัยที่จะ format เอง: กด *Format flash* (ลบไฟล์ทั้งหมด) |
| `[FS] CM55 never answered the XIP guard` | CM55 ไม่ได้รันเฟิร์มแวร์ v1.3.0 ขึ้นไป: flash ทั้งสามคอร์ (`make program`) |
| ค่าหายหลังรีสตาร์ท | ดู `[CFG] save ... failed`; การ์ด Time & storage ต้องเห็นชื่อไฟล์ใน *saved* |
| การ์ดเวลาขึ้น `waiting…` / `[NTP] cannot resolve` | UDP 123 ถูกบล็อก: ลอง `time.google.com`, `th.pool.ntp.org` หรือ NTP server ในวง LAN |

## 15.7 กฎ

| อาการ | ทางแก้ |
|---|---|
| กฎไม่ทำงาน | การ์ดขึ้น `now: --` = เซนเซอร์ไม่ตอบ; กฎที่อิงเวลาต้องได้เวลาจาก NTP ก่อน; ดู `[RULE] ... fired` |
| ข้อความไทยบนจอเป็นสี่เหลี่ยม | flash v1.3.0 ขึ้นไปทั้งสองคอร์ (ฟอนต์อยู่ฝั่ง CM55) |

## 15.8 Edge AI

| อาการ | ทางแก้ |
|---|---|
| Record ขึ้น `CM55 AI not running` | CM55 ไม่ได้รัน v1.4.0 ขึ้นไป: flash ทั้งสามคอร์ |
| `sensor sends no data` | แหล่งนั้นไม่ทำงาน: Motion = BMI270, Sound = ไมค์ PDM, Radar = BGT60 (ดูการ์ดของแต่ละเซนเซอร์) |
| ความแม่นยำตอนเทรนสูงแต่ใช้จริงทายผิด | ตัวอย่างน้อย/คล้ายกันเกินไป: อัดเพิ่มในสภาพจริง, เพิ่ม label “เฉย ๆ/อื่น ๆ”, เพิ่ม threshold, ใช้ FOR ในกฎ |

## 15.9 Modbus

ดู [Modbus → แก้ปัญหา](08-modbus.md#87-แก้ปัญหา)

## 15.10 ยังไม่หาย?

เปิด issue ด้วยแบบฟอร์ม *Bug report* ใส่เวอร์ชันเฟิร์มแวร์, สิ่งที่ทำ, สิ่งที่คาดหวัง และ serial log ตั้งแต่บูต
