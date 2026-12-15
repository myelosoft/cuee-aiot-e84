# 6. Edge AI — AI Studio

[สารบัญ](README.md) · [English](../en/06-edge-ai.md)

![AI Studio](../images/web_ai_studio.png)

สอนบอร์ดให้รู้จัก **ท่าทาง** (IMU), **เสียง** (ไมโครโฟน) หรือ **การเคลื่อนไหวหน้าเรดาร์** ด้วยการให้ดูตัวอย่าง —
แนวเดียวกับ Edge Impulse แต่ทำทั้งหมดในหน้าเว็บของบอร์ดเอง

- ไม่ต้องสมัครบริการคลาวด์ ไม่ต้องลง Python ไม่ต้อง build เฟิร์มแวร์ใหม่
- ใช้ได้แม้ไม่มีอินเทอร์เน็ต รวมถึงตอนต่อเครือข่าย setup (SoftAP) ของบอร์ด

## 6.1 ขั้นตอน (ราว 10 นาที)

1. เว็บแดชบอร์ด → การ์ด **AI Studio** → เลือกแท็บ **Motion**, **Sound** หรือ **Radar**
2. **Collect** เพิ่ม label อย่างน้อย 2 อัน (กด *use these* เพื่อใช้ชุดเริ่มต้น เช่น `idle / wave / shake`)
   กด **● Record** (1 ตัวอย่าง) หรือ **× 10** (อัดต่อกัน 10 ครั้ง เว้น 0.7 s) ระหว่างอัดให้ทำท่าหรือส่งเสียงนั้นค้างไว้
   ควรมี 10–20 ตัวอย่างต่อ label · *show* ดูกราฟ, ▶ ฟังเสียงที่อัด, ลบตัวอย่างที่ไม่ดีทิ้งได้
3. **Train** เลือกขนาดเครือข่ายแล้วกด *Train* เทรนในเบราว์เซอร์ 1–5 วินาที ได้ความแม่นยำกับตัวอย่างที่กันไว้ 20 %
   และ confusion matrix (แถว = ของจริง, คอลัมน์ = ที่โมเดลทาย)
4. **Test once** อัด 1 หน้าต่างแล้วให้โมเดลในเบราว์เซอร์ทาย · **Deploy** ส่งโมเดลลงบอร์ด บันทึกลง flash และเริ่มทำงานทันที
5. **On the board now** แสดงความน่าจะเป็นของทุก label แบบสดจากบอร์ด และหน้า Home บนจอ LCD แสดงผลด้วย

ข้อมูลที่อัดเก็บ **ในเบราว์เซอร์** (IndexedDB — ปิดแท็บแล้วยังอยู่) *Export dataset* บันทึกเป็นไฟล์ `.json`
แล้ว *Import* บนเครื่องอื่นได้ · *Download .cai* เก็บไฟล์โมเดล

> เคล็ดลับ: ใส่ label “เฉย ๆ/อื่น ๆ” เสมอ และอัดในสภาพจริง (หลายมุม หลายคน มีเสียงรบกวน) ถ้าความแม่นยำตอนเทรนสูงแต่ใช้จริงทายผิด
> แปลว่าตัวอย่างน้อยหรือคล้ายกันเกินไป

## 6.2 บอร์ดคำนวณอะไร

| แหล่ง | หนึ่งตัวอย่าง | feature (เหมือนกันทั้งบนบอร์ดและในเบราว์เซอร์) | เหมาะกับ |
|---|---|---|---|
| Motion | 2 s ของ accel + gyro ที่ 50 Hz | ต่อแกน: mean, std, min, max, การเปลี่ยนแปลง, zero-crossing, สเปกตรัม 0.5–5 Hz (96 ค่า) | โบกมือ, เขย่า, เอียง, เดิน, เคาะ |
| Sound | 1 s ที่ 16 kHz | log-mel 24 แถบ × 15 เฟรม + ค่าเฉลี่ย/สูงสุดต่อแถบ (408 ค่า) | ตบมือ, ผิวปาก, เคาะ, เสียงเครื่องจักร, เงียบ |
| Radar | 1 s ของ range profile 20 เฟรม | การเปลี่ยนแปลงของแต่ละช่วงระยะตามเวลา + ระดับเฉลี่ย (336 ค่า) | ห้องว่าง/มีคน, โบกมือหน้าบอร์ด, เดินเข้า/ออก |

โมเดลคือ **neural network แบบ dense** ขนาดเล็ก (1–2 hidden layer, สูงสุด 8 label) โหลดได้หนึ่งโมเดลต่อแหล่ง
จึงรันพร้อมกันได้ 3 โมเดล แต่ละโมเดลรันบน **CPU ของ CM55 ทุก 0.5 วินาที** (ไม่ใช้ NPU) Edge AI กับ Vision จึงทำงานพร้อมกันได้
ถ้าความน่าจะเป็นสูงสุดต่ำกว่าค่า *sure enough at* ผลจะเป็น `?`

## 6.3 เอาผลไปใช้

- **กฎอัตโนมัติ:** ตัวแปร `ai_motion`, `ai_sound`, `ai_radar` (ข้อความ = label) และ `ai_motion_score`, `ai_sound_score`,
  `ai_radar_score` (%) เช่น IF *AI: motion* = `wave` FOR 1 s THEN LED 1 on — ใช้ FOR กันการทายพลาดชั่วขณะ
- **MQTT:** telemetry มี `ai_motion`, `ai_motion_score`, … และ topic `<base>/ai` ส่งทันทีเมื่อผลเปลี่ยน
  `{"source":"motion","label":"wave","score":93,"time":"…"}`
- **Home Assistant:** sensor *AI motion*, *AI sound*, *AI radar*
- **Node-RED:** flow ชุด dashboard มีกลุ่ม *On-board AI*
- **จอ LCD:** แถบ AI บนหน้า Home
- **Web API:** ดูด้านล่าง

## 6.4 Web API

| Method | Path | พารามิเตอร์ | ผล |
|---|---|---|---|
| GET | `/api/ai` | — | โมเดลที่โหลด, label, ความน่าจะเป็น, เวลาคำนวณ (`infer_us`), threshold |
| POST | `/api/ai/capture` | `src=motion\|sound\|radar` | รอหน้าต่างใหม่แล้วส่งข้อมูลดิบกลับ (binary: float32 สำหรับ motion/radar, int16 สำหรับเสียง) |
| POST | `/api/ai/model` | `src=` + body = ไฟล์ `.cai` (`application/octet-stream`, ≤ 128 KB) | โหลดโมเดลลง CM55 และบันทึกลง flash |
| POST | `/api/ai/unload` | `src=` | เอาโมเดลออก |
| POST | `/api/ai/threshold` | `src=&thr=0..100` | ความมั่นใจขั้นต่ำ |

## 6.5 ไปต่อด้วย Python

```bash
pip install numpy
python3 tools/ai/cuee_ai.py info   cuee-ai-motion.json                  # ดู dataset ที่ export มา
python3 tools/ai/cuee_ai.py train  cuee-ai-motion.json -o gesture.cai --hidden 64,32 --epochs 120
python3 tools/ai/cuee_ai.py eval   gesture.cai cuee-ai-motion.json      # confusion matrix
python3 tools/ai/cuee_ai.py deploy gesture.cai --host 192.168.1.57
python3 tools/ai/cuee_ai.py capture sound --host 192.168.1.57 -o one.bin  # ข้อมูลดิบจากบอร์ด
```

- รูปแบบไฟล์ `.cai` อธิบายไว้ใน [`proj_cm55/ai/ai_model.h`](../../proj_cm55/ai/ai_model.h)
- feature เขียนไว้ 3 ที่ — C บนบอร์ด (`proj_cm55/ai/ai_dsp.c`), JavaScript ในเบราว์เซอร์ (`proj_cm33_ns/web/ai_core.js`)
  และ Python (`tools/ai/cuee_ai.py`) — และ `python3 tests/host/ai_parity.py` ยืนยันว่าได้ค่าเดียวกัน
  **ถ้าแก้ feature ต้องแก้ทั้งสามที่** แล้วรันทดสอบ parity

## 6.6 ข้อจำกัด

- เป็น dense network ขนาดเล็ก ไม่ใช่ CNN เหมาะกับท่าทาง เสียงสั้น ๆ และรูปแบบเรดาร์ง่าย ๆ ไม่ใช่ keyword spotting คุณภาพสูง
- หนึ่งโมเดลต่อแหล่ง
- dataset อยู่ในเบราว์เซอร์ ไม่ได้อยู่บนบอร์ด — ล้าง cache ของเบราว์เซอร์แล้วหาย ให้ Export เก็บไว้
- ระหว่างกด *Record* เว็บเซิร์ฟเวอร์ตอบคำขออื่นช้าลง 1–2 วินาที
- ยังไม่ได้วัดเวลาคำนวณบน CM55 จริง (ประเมินว่าต่ำกว่า 5 ms สำหรับเสียงซึ่งหนักที่สุด — ดู `infer_us`)
