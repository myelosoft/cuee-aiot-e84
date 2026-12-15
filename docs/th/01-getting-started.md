# 1. เริ่มต้นใช้งาน

[สารบัญ](README.md) · [English](../en/01-getting-started.md)

คู่มือนี้พาตั้งแต่ดาวน์โหลดซอร์สจนบอร์ดแสดงค่าสดบนมือถือ ครั้งแรกเผื่อเวลาประมาณหนึ่งชั่วโมง (ส่วนใหญ่เป็นการติดตั้งและดาวน์โหลด)
ครั้งต่อไป build ใหม่ใช้เวลาไม่กี่นาที

> **ยังไม่มีบอร์ด หรือยังไม่ได้ลง ModusToolbox?** ลองเว็บแดชบอร์ดทั้งหน้าบน PC ได้ในหนึ่งนาที:
> [1.10 ลองโดยไม่มีบอร์ด](#110-ลองโดยไม่มีบอร์ด)
> **อาจารย์** ที่จะเตรียมบอร์ดสำหรับทั้งชั้นเรียน ดู [การเรียนและการสอน](17-learning-and-teaching.md#174-การจัดการเรียนการสอนในชั้น)
> คำศัพท์ที่ไม่คุ้น ดูได้ที่ [อภิธานศัพท์](18-glossary.md)

## 1.1 สิ่งที่ต้องมี

| รายการ | หมายเหตุ |
|---|---|
| TESAIoT Development Kit | SoM KIT_PSE84_AI บนบอร์ดฐาน QWA309 (กล้อง OV7675 ไม่บังคับ) |
| สาย USB-C | เสียบช่อง **KitProg3** — เป็นทั้งช่อง flash และ serial console |
| ModusToolbox **3.6** | BSP ทดสอบกับ 3.6 (บังคับรุ่นอื่นได้ด้วย `CUEE_MTB_VERSION=x.y` แต่ต้องทดสอบเอง) |
| shell | Windows: **modus-shell** (เมนู Start → ค้น “modus-shell”) · Linux/macOS: terminal ปกติ (macOS ต้องใช้ bash ≥ 4 จาก Homebrew) |
| พื้นที่ว่าง | ราว 2 GB สำหรับไลบรารี (`mtb_shared/`) |
| ไม่บังคับ | มือถือ (ตั้ง Wi-Fi), serial terminal 115200 8N1, เราเตอร์ที่ออกอินเทอร์เน็ตได้ (สำหรับ MQTT และ NTP) |

### ติดตั้ง ModusToolbox (ครั้งเดียวต่อเครื่อง 30–60 นาที)

1. ดาวน์โหลด **ModusToolbox Setup** จากหน้า ModusToolbox ของ Infineon แล้วรัน บางแพ็กเกจจะให้ล็อกอินด้วยบัญชี Infineon (สมัครฟรี)
2. เลือกติดตั้ง **ModusToolbox Tools Package 3.6**, **Arm GNU Toolchain (GCC)**, **Edge Protect Security Suite** และ
   **Programming Tools** ส่วน IDE (Eclipse หรือ VS Code) ไม่บังคับ เพราะโปรเจกต์นี้ build จาก command line
3. Windows: เปิด **modus-shell** จากเมนู Start แล้วพิมพ์ `make --version` ถ้าขึ้น *GNU Make* แปลว่าพร้อม
   ทุกคำสั่งในคู่มือนี้พิมพ์ในหน้าต่างนี้

> เก็บโปรเจกต์ไว้ใน path สั้น ๆ ที่ **ไม่มีช่องว่างและไม่มีตัวอักษรไทย** เช่น `C:\mtb\cuee-aiot-e84`
> path ที่มีช่องว่างเป็นสาเหตุอันดับหนึ่งที่ build ครั้งแรกไม่ผ่าน

## 1.2 เอาซอร์สมา

```bash
git clone https://github.com/myelosoft/cuee-aiot-e84.git
cd cuee-aiot-e84
```

ไม่มี `git`? ที่หน้า GitHub กด **Code → Download ZIP** แล้วแตกไฟล์ (ดูเคล็ดลับเรื่อง path ด้านบน) ไม่ว่าแบบไหน โฟลเดอร์ที่ **ครอบ** โปรเจกต์จะเป็น workspace ของ ModusToolbox
และ `mtb_shared/` จะถูกสร้างข้าง ๆ โปรเจกต์

```
Downloads/
  cuee-aiot-e84/   ← โปรเจกต์นี้
  mtb_shared/      ← สร้างให้เองตอน setup
```

> ใน modus-shell `C:\Users\me\Downloads` คือ `/cygdrive/c/Users/me/Downloads`
> เคล็ดลับ: พิมพ์ `cd ` แล้วลากโฟลเดอร์จาก Explorer มาวางในหน้าต่าง

## 1.3 ครั้งแรกครั้งเดียว — setup

```bash
bash tools/setup.sh
```

สคริปต์รัน `make getlibs` ให้ทั้งสามคอร์แล้วใส่ patch ของไลบรารีใน `patches/` ใช้เวลา 5–15 นาทีตามความเร็วเน็ต
และต้องจบด้วย **`Setup done.`** รันซ้ำได้ไม่เสียหาย — ให้รันใหม่ทุกครั้งที่ release ใหม่เพิ่มไลบรารี ([changelog](../../CHANGELOG.md) จะบอก)

## 1.4 ทุกครั้ง — build แล้ว flash

```bash
make build -j8 CUEE_WIFI_COUNTRY=WHD_COUNTRY_THAILAND
make program
```

- **รู้ได้อย่างไรว่าสำเร็จ?** build จบโดยไม่มีบรรทัด `error:` และมีไฟล์ `build/app_combined.hex` (`ls build/app_combined.hex`)
  ส่วน `make program` จบโดยไม่มี error และบอร์ดรีสตาร์ท
- `-j8` คือ “compile พร้อมกัน 8 ไฟล์” ถ้าโน้ตบุ๊กช้าใช้ `-j4`
- build ครั้งแรกใช้เวลาหลายนาที เพราะโมเดล Vision สองตัวเป็น array ภาษา C ขนาดใหญ่ (~15 MB ต่อไฟล์) ครั้งต่อไป compile เฉพาะไฟล์ที่แก้
- `CUEE_WIFI_COUNTRY=WHD_COUNTRY_THAILAND` ทำให้เห็นเราเตอร์ช่อง 12–13 ถ้าไม่ใส่จะใช้รหัสประเทศ US (ตามที่ TESAIoT ทดสอบไว้)
- **จบ `make program` แล้ว ถอดสาย USB นับ 10 แล้วเสียบใหม่** ไฟ backlight ของจอต้องการไฟเลี้ยงแบบเย็น ถ้ารีเซ็ตด้วย debugger
  อย่างเดียวจอจะดำทั้งที่เฟิร์มแวร์ทำงานอยู่
- ห้าม flash ด้วย `openocd` ตรง ๆ เพราะภาพข้ามไปถึง QSPI flash ภายนอก ใช้ `make program` (หรือ ModusToolbox Programmer กับไฟล์ hex รวม)

### ถ้า `make program` หาบอร์ดไม่เจอ

อัปเดตเฟิร์มแวร์ KitProg3 ด้วย `fw-loader` ซึ่งอยู่ใน ModusToolbox **Programming Tools** (ไม่ได้อยู่ใน `tools_3.6`)

```bash
FWL=/cygdrive/c/Infineon/Tools/ModusToolboxProgtools-1.9/fw-loader/bin/fw-loader.exe
"$FWL" --device-list     # ต้องเห็น KitProg3
"$FWL" --update-kp3      # เสร็จแล้วถอด-เสียบ USB
```

ถ้าโฟลเดอร์ไม่ใช่ `-1.9` ให้ดูใน `C:\Infineon\Tools\`

## 1.5 เปิดเครื่องครั้งแรก

1. เปิด serial terminal **115200 8N1** ที่พอร์ต COM ของ KitProg3 จะเห็นประมาณนี้

   ```
   [SENS] I2C 1.8V bus: 0x44 0x68 0x77
   [BMM350] ready (chip ID 0x33, 25 Hz, avg 4)
   [FS] mounted
   [NET] SoftAP "CUEE-E84-1A2B" (ch 6) up, password "cuee1234", http://192.168.10.1/
   [HB] t=30s tasks=NN heap_free=NNNNN sensors=0x3f cm55=ok ip=- mqtt=off (SoftAP up: http://192.168.10.1/)
   ```

   บรรทัด `[HB]` (heartbeat) ออกทุก 10 วินาที เป็นวิธีตรวจสุขภาพบอร์ดที่เร็วที่สุด
2. ถ้ายังไม่เคยบันทึก Wi-Fi บอร์ดจะเข้า **Setup mode** หน้า Home บนจอแสดง QR — สแกนด้วยมือถือเพื่อเข้าร่วม
   `CUEE-E84-xxxx` (รหัส `cuee1234`) แล้วเปิด **http://192.168.10.1/**
3. การ์ด **Wi-Fi** บนเว็บ กด *Scan* → เลือกเครือข่าย → ใส่รหัส → *Join*
   (หรือทำบนจอ: หน้า Wi-Fi → *Scan* → แตะชื่อ → พิมพ์รหัสด้วยคีย์บอร์ดบนจอ)
4. ระหว่าง join เครือข่าย setup จะดับชั่วคราว (วิทยุมีช่องเดียว) ถ้าสำเร็จ จอจะขึ้น IP ใหม่และ QR ใหม่
   ให้มือถือกลับไปใช้ Wi-Fi ปกติแล้วสแกน QR นั้น ถ้าไม่สำเร็จเครือข่าย setup จะกลับมาเอง

รหัส Wi-Fi ถูกบันทึกลง flash หลัง join สำเร็จ บอร์ดจึงต่อเองทุกครั้งที่เปิด
ถ้าอยากใส่ Wi-Fi ไว้ตั้งแต่ตอน build ให้แก้ `WIFI_STA_SSID` และ `WIFI_STA_PASSWORD` ใน `proj_cm33_ns/app_config.h`
(ค่าที่บันทึกไว้บน flash มีลำดับสำคัญกว่า กด *Forget saved* เพื่อกลับไปใช้ค่าใน `app_config.h`)

## 1.6 ลองอะไรต่อ

- เอียงบอร์ด หมุนครบรอบ (เข็มทิศคาลิเบรตเอง) โบกมือหน้าเรดาร์ ตบมือ หมุนลูกบิด — ดูค่าบน[เว็บแดชบอร์ด](04-screen-and-web.md)ขยับตาม
- เปิดกล้อง: จอ → **Vision** → *Start* → *Detect* ([Vision](05-vision.md))
- สอนท่าทางให้บอร์ดใน **AI Studio** ([Edge AI](06-edge-ai.md))
- กดปุ่ม **Mosquitto** ในการ์ด MQTT แล้วดูข้อมูลจาก PC ([MQTT](07-mqtt.md))

## 1.7 อัปเดตเป็น release ใหม่

1. `git pull` (หรือแตก zip ใหม่ **ทับ** โฟลเดอร์เดิม เลือก *Replace all*) — `mtb_shared/` เดิมใช้ต่อได้
2. ถ้า release นั้นเพิ่มไลบรารี หรือ build บ่นหาไลบรารี ให้รัน `bash tools/setup.sh` หนึ่งครั้ง
3. `make build -j8 CUEE_WIFI_COUNTRY=WHD_COUNTRY_THAILAND` แล้ว `make program`
4. ถ้าเปลี่ยนตัวเลือก build แล้วผลไม่เปลี่ยน ให้ `make clean` แล้ว build ใหม่

ค่าที่บันทึกไว้บน flash ยังอยู่หลังอัปเดตเฟิร์มแวร์

## 1.8 ตัวเลือก build

ใส่ต่อท้าย `make build` ได้หลายตัวพร้อมกัน

| ตัวเลือก | ความหมาย |
|---|---|
| `CUEE_WIFI_COUNTRY=WHD_COUNTRY_THAILAND` | รหัสประเทศ Wi-Fi (ค่าเริ่ม US) — TH เปิดช่อง 12–13 |
| `VISION_MODELS=det` / `cls` / `"cls det"` | เลือกโมเดล Vision ที่ฝังใน CM55 (ค่าเริ่ม ทั้งสอง) ใช้โมเดลเดียวจะได้ flash ของ CM55 คืนราว 2.5 MB |
| `CUEE_CAM_CLKRC=0x09` | ลดความเร็วกล้องลงครึ่งหนึ่ง (~2.5 fps) ถ้าภาพมีเส้นสี (ค่าเริ่ม `0x04` = 5 fps) |
| `CUEE_CAM_IRQ_PRIO=0` | priority ของ interrupt บรรทัดกล้อง (0 = สูงสุด, ค่าเริ่ม) |
| `CONFIG=Debug` | build แบบ debug (`-Og`) ถ้า CM55 ล้น 6 MB ให้ใช้คู่กับ `VISION_MODELS=det` |
| `CUEE_WORKSPACE=/path` | ตำแหน่ง `mtb_shared/` ถ้าไม่ได้อยู่ข้างโปรเจกต์ |
| `CUEE_MTB_VERSION=x.y` | ใช้ ModusToolbox รุ่นอื่นที่ไม่ใช่ 3.6 (ยังไม่ได้ทดสอบ) |

## 1.9 ทำแพ็กเกจ release

```bash
./tools/make_release.sh            # ใช้ผล build ที่มีอยู่
./tools/make_release.sh --build    # build ก่อน
```

ได้ `dist/cuee-e84-v<เวอร์ชัน>/` และไฟล์ `.zip` ที่มี hex สำหรับ flash, ELF ของแต่ละคอร์ไว้ debug, flow ของ Node-RED,
เครื่องมือบน PC, README และ `SHA256SUMS`

ไฟล์ image มีไลบรารีของ Infineon อยู่ด้วย flash ลงบอร์ดของตัวเองได้ตามสบาย แต่อ่าน
[Binary releases](../CREDITS.md#binary-releases) ก่อนแจกไฟล์ `.hex` ออกนอกแล็บ

## 1.10 ลองโดยไม่มีบอร์ด

เร็วที่สุด: เปิด[เดโมสด](https://myelosoft.github.io/cuee-aiot-e84/demo/) — หน้าเดียวกันนี้ในเบราว์เซอร์ ไม่ต้องติดตั้งอะไร

mock server คือบอร์ดจำลองที่เสิร์ฟหน้าเว็บตัวจริงพร้อมค่าทดสอบที่ขยับตลอด ทุกการ์ดใช้ได้ รวมถึง AI Studio, กฎ และ Modbus
ต้องการแค่ Python 3 — ไม่ต้องมีบอร์ด ไม่ต้องลง ModusToolbox ไม่ต้องลงแพ็กเกจเพิ่ม

```bash
python3 tools/dashboard_mock_server.py
# แล้วเปิด http://127.0.0.1:8765/ ในเบราว์เซอร์ (กด Ctrl+C เพื่อหยุด)
```

Windows ที่ไม่ได้ใช้ modus-shell: ติดตั้ง Python 3 จาก python.org (ติ๊ก *Add python.exe to PATH*) เปิด *Command Prompt*
ในโฟลเดอร์โปรเจกต์ แล้วรัน `python tools\dashboard_mock_server.py`

ถ้าจะฝึก MQTT และ Node-RED โดยไม่มีบอร์ด ใช้บอร์ดจำลอง ([Node-RED และเครื่องมือ](11-node-red-and-tools.md#112-ตัวจำลองบอร์ด-mqtt))

```bash
pip install paho-mqtt
python3 tools/mqtt_board_sim.py        # ส่งข้อมูลเหมือนบอร์ดจริงไปที่ test.mosquitto.org
```
