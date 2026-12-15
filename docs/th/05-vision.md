# 5. Vision — กล้อง + NPU

[สารบัญ](README.md) · [English](../en/05-vision.md)

![Vision บนจอ](../images/lcd_vision.png)

*เรนเดอร์บน PC ด้วยโมเดลและโค้ด decode ตัวเดียวกับบนบอร์ด ตัวเลขเวลาเป็นค่าจำลอง (วัดบนบอร์ดจริง: YOLOv8n ประมาณ 62 ms
ต่อเฟรม กล้อง 5 fps) ภาพทดสอบ: `bus.jpg` ของ Ultralytics (AGPL-3.0) เบลอใบหน้าแล้ว*

กล้อง OV7675 ส่งภาพให้ NPU Arm Ethos-U55 ซึ่งรัน **YOLOv8n** (object detection, COCO 80 คลาส) หรือ
**YOLOv8n-cls** (image classification, ImageNet 1000 คลาส) ทุก layer ของทั้งสองโมเดลรันบน NPU

## 5.1 ใช้งาน

1. จอ → แท็บ **Vision** → *Start* (หรือการ์ด **Vision** บนเว็บ)
2. เลือก *Classify* หรือ *Detect*
3. ครั้งแรกที่กด *Start* จอจะค้างราวครึ่งวินาทีระหว่างตั้งรีจิสเตอร์กล้อง ~100 ตัวผ่าน I2C

ผลลัพธ์

- **บนจอ:** กรอบ + ชื่อคลาส + % (detection) หรือ top-1 ตัวใหญ่ + รายการ top-5 (classification) และแถบสถานะบอกเวลา NPU,
  inference ต่อวินาที และ fps ของกล้อง
- **บนเว็บ:** ภาพ 160×120 ทุก ~200 ms พร้อมกรอบเดียวกัน, top-5 และเวลา
- **ช่องทางอื่น:** topic MQTT `<base>/vision`, ตัวแปรของกฎ `vision_top`, `vision_score`, `vision_objects` และ `GET /api/vision`

ตัวเลือกภาพ (จอและเว็บ): *Mirror* / *Flip* (รีจิสเตอร์ MVFP ของกล้อง), *R⇄B* / *Bytes* (ถ้าสีเพี้ยน) และ threshold ของ detection

![Vision บนเว็บ](../images/web_vision.png)

## 5.2 โมเดลและตัวเลข

| | Classification | Object detection |
|---|---|---|
| โมเดลที่ติดมา | YOLOv8n-cls (ImageNet 1000 คลาส) | YOLOv8n (COCO 80 คลาส) |
| อินพุตเครือข่าย | 160×160 — crop สี่เหลี่ยมจัตุรัสกลางภาพ | 256×192 — ย่อภาพ 320×240 ทั้งเฟรม (4:3 พอดี ไม่ต้อง pad) |
| ขนาดหลัง Vela | 2.43 MB | 2.84 MB |
| op ที่อยู่บน NPU | 113/113 (100 %) | 255/255 (100 %) |
| เวลา NPU (ค่าประมาณของ Vela ที่ 400 MHz) | ~17 ms | ~30 ms |
| เวลา NPU **วัดบนบอร์ด** (อ่าน weight จาก QSPI ผ่าน XIP) | — | **62 ms**; 5.2 inference/s รวม pre/post |
| int8 บนบอร์ดเทียบโมเดล float (`.pt`) บน PC (COCO128 128 ภาพ) | top-1 ตรงกัน 71 %; top-1 ของ float อยู่ใน top-5 ของ int8 97 % | เจอกล่องของ float 92 % (IoU > 0.5 คลาสเดียวกัน), precision 97 % |

## 5.3 แปลงอย่างไรให้อยู่บน NPU 100 %

`tools/vision/pt2fw.py` แปลง `.pt` ของ Ultralytics เป็น `proj_cm55/vision/models/model_<det|cls>.c`

1. **ตัดหัว Detect ให้จบที่ conv ดิบ** (box logits 64 ช่อง + class logits ต่อสเกล) ส่วน DFL, sigmoid และ NMS ทำเป็นภาษา C
   บน CM55 (`vision_post.c`) กล่องกับคะแนนจึงไม่ต้องอัดลง tensor int8 ตัวเดียวกัน
2. **แยก `cv1` ของทุกบล็อก C2f/C3k2** เป็น conv สองตัว — ไม่อย่างนั้น onnx2tf จะใส่ TRANSPOSE 18 ตัวที่ NPU ทำไม่ได้
3. **ยุบ TRANSPOSE ที่เหลือ** รอบ CONCAT ใน `.tflite` (ตรวจแล้วผลไม่เปลี่ยนแม้ 1 LSB)
4. **quantize เป็น int8** (ทั้งอินพุตและเอาต์พุต) ด้วยภาพ calibration ที่ย่อ **แบบเดียวกับเฟิร์มแวร์ทุกบิต**
   (box filter ภาษา C ใน `vision_pre.c` ↔ numpy ใน `pt2fw.py`)
5. **คอมไพล์ด้วย Vela 4.2** สำหรับ `ethos-u55-128` แล้วเขียน array ภาษา C พร้อมรายงาน JSON

ทดลอง YOLO11n (detect) แล้ว: แปลงผ่าน, 374/383 op อยู่บน NPU (TRANSPOSE 9 ตัวในบล็อก attention C2PSA ตกไปทำบน CM55
แต่ tensor เล็กมาก 6×8), Vela ประเมิน ~29 ms, 2.47 MB — เลือก YOLOv8n เพราะอยู่บน NPU 100 %

## 5.4 ใช้โมเดลของตัวเอง

```bash
python3 -m venv ~/venv-vision && . ~/venv-vision/bin/activate
pip install -r tools/vision/requirements.txt          # ครั้งเดียว ~6 GB รวม torch + tensorflow

# detection (อินพุตเริ่มต้น 256x192) — เขียนทับ proj_cm55/vision/models/model_det.c
python3 tools/vision/pt2fw.py runs/detect/train/weights/best.pt --calib path/to/your/images/

# classification (อินพุตเริ่มต้น 160x160) — เขียนทับ model_cls.c
python3 tools/vision/pt2fw.py runs/classify/train/weights/best.pt --imgsz 224 224 --calib path/to/images/
```

แล้ว build และ flash ตามปกติ ชื่อคลาสจาก `.pt` ถูกฝังไปด้วย สคริปต์พิมพ์รายงาน (จำนวน op บน NPU, ขนาด, tensor arena,
เวลาโดยประมาณ) และบันทึกไว้ใน `model_<slot>.json`

- รองรับ Ultralytics **Detect** (YOLOv8 / YOLO11 ที่ใช้หัว Detect แบบ DFL) และ **Classify** ขนาดอินพุตต้องหาร 32 ลงตัว
  ไม่เกิน 320×320 (`VISION_MAX_IN_W/H`)
- `--calib`: ภาพแนวเดียวกับที่จะใช้จริง 100–300 ภาพ ถ้าไม่ใส่ สคริปต์จะดาวน์โหลด COCO128
- op ที่ตกไป CPU ยังรันได้ (TFLM บน CM55) แค่ช้าลง
- **งบ flash:** ส่วนของ CM55 มี 6 MB โค้ดใช้ ~0.6 MB สองโมเดลที่ติดมาใช้ 5.3 MB ถ้าโมเดลของคุณใหญ่กว่า ให้ build เฉพาะ slot ที่ใช้
  `make build VISION_MODELS=det` (หรือ `cls`) ปุ่มของ slot ที่ไม่มีจะถูกปิดเอง
- tensor arena จองจาก heap ของ CM55 ตามโมเดลที่ใหญ่ที่สุด (YOLOv8n ~455 KB)

## 5.5 ขาและสวิตช์ของกล้อง

- กล้อง OV7675 เสียบที่ช่องกล้องของ SoM (สาย DVP)
- **P17.7 = SW5 = PWDN ของกล้อง** และ **P17.5 = SW6 = RESET ของกล้อง** — ดู[ขาที่ใช้ร่วมกัน](02-hardware.md#24-ขาที่ใช้ร่วมกัน--อ่านก่อนต่ออะไรเพิ่ม)
  ระหว่างกล้องทำงาน SW5 อ่านได้ 0 เสมอ และการกด SW6 จะรีเซ็ตกล้อง
- เปิดกล้องพร้อม Modbus ไม่ได้ (ขาเดียวกัน) เฟิร์มแวร์จะปฏิเสธพร้อมบอกเหตุผล
- ขาข้อมูลกล้อง P16.x ซ้อนกับ CAN และ mikroBUS อย่าเสียบอุปกรณ์ที่ขับขาเหล่านั้น
- SCCB (I2C ของกล้อง) อยู่บน SCB5 ร่วมกับทัช/CapSense/RGB จึงสั่งงานจาก GFX task เท่านั้น
- ไดรเวอร์ใน `proj_cm55/vision/camera/` เป็นของ Infineon ที่ TESAIoT ปรับคุณภาพภาพ (Apache-2.0) ตั้งเป็น QVGA 320×240
  ให้ตรงกับ DMA ใน BSP, 5 fps (`CUEE_CAM_CLKRC=0x04`)

### เส้นสีแนวนอน (ปัญหาที่รู้อยู่)

DMA ต่อบรรทัดถูก re-arm ใน interrupt ของ HREF ถ้า interrupt มาช้า บรรทัดนั้นจะเสีย เฟิร์มแวร์ตั้ง priority เป็น 0 (สูงสุด) ไว้แล้ว
ถ้ายังมีเส้น: (1) เทียบโหมด Classify กับ Detect — ถ้าโหมด Detect มีมากกว่า แปลว่า NPU แย่งบัสกับ DMA
(2) build ด้วย `CUEE_CAM_CLKRC=0x09` (~2.5 fps) แม้มีเส้น classification และ detection ยังใช้งานได้
ทางแก้ถาวรน่าจะเป็นการให้ DMA re-arm ตัวเองด้วย descriptor chain

## 5.6 ไลเซนส์ของโมเดล

น้ำหนัก YOLOv8n / YOLOv8n-cls ที่ติดมาและไลบรารี Ultralytics เป็น **AGPL-3.0** ใช้เรียน วิจัย และใช้ภายในได้
แต่ถ้า **แจกจ่ายเฟิร์มแวร์** ที่มีโมเดลเหล่านี้ (หรือโมเดลที่เทรนต่อจากมัน) ต้องทำตามเงื่อนไข AGPL-3.0
(โดยย่อ: ให้ผู้รับเข้าถึงซอร์สที่สอดคล้องกัน เช่น ลิงก์ repo นี้พร้อมส่วนที่คุณแก้) หรือซื้อ Ultralytics Enterprise License
หรือเทรนสถาปัตยกรรมที่ไลเซนส์ผ่อนกว่า (เช่น MobileNet) — นี่เป็นสรุป ไม่ใช่คำแนะนำทางกฎหมาย ควรอ่านไลเซนส์หรือปรึกษาฝ่ายกฎหมาย
ไฟล์เฟิร์มแวร์ที่ build แล้วมีไลบรารีของ Infineon ภายใต้ Infineon EULA ซึ่งเข้ากับเงื่อนไข AGPL-3.0 ไม่ได้ ดู
[Binary releases](../CREDITS.md#binary-releases) ก่อนเผยแพร่ไฟล์ `.hex` ที่มีโมเดลเหล่านี้

ฝั่งเฟิร์มแวร์ (`vision_pre.c`, `vision_post.c`, `vision.c`) ไม่ผูกกับ Ultralytics แต่ `pt2fw.py` รับเฉพาะ `.pt` ของ Ultralytics
โมเดลอื่นให้ใช้ฟังก์ชันใน `pt2fw.py` เป็นต้นแบบสำหรับขั้น export → int8 → Vela → array ภาษา C
