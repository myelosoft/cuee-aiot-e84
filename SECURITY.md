# Security policy

**English** · [ภาษาไทย](#ภาษาไทย)

## Scope and design assumptions

This firmware is built for **teaching and lab use on trusted networks**. By design:

- the web dashboard and HTTP API have **no authentication and no HTTPS**;
- Wi-Fi and MQTT passwords are stored **unencrypted** on the external flash;
- the defaults point to **public MQTT brokers**, where anyone who knows the topic can read data and send commands
  (configuration commands are always refused over MQTT; Modbus writes over MQTT are off unless enabled);
- there is no secure boot chain beyond Infineon’s standard flow, and no signed firmware updates.

Do not expose the board to the internet or use it to control equipment where a malicious command could cause harm.
For anything beyond the lab: use a broker with user/password and TLS, untick *accept commands*, keep Modbus writes
from MQTT off, and put the board on an isolated network.

## Supported versions

Only the latest release receives fixes.

## Reporting a vulnerability

Please **do not open a public issue** for a security problem. Use GitHub’s *Report a vulnerability*
(private vulnerability reporting) on this repository, or contact the maintainers privately. Include the firmware
version, what an attacker can do, and how to reproduce it. We aim to reply within two weeks.

---

## ภาษาไทย

### ขอบเขตและสมมติฐานของการออกแบบ

เฟิร์มแวร์นี้ทำมาเพื่อ **การสอนและงานแล็บบนเครือข่ายที่ไว้ใจได้** โดยตั้งใจให้

- เว็บแดชบอร์ดและ HTTP API **ไม่มีการยืนยันตัวตนและไม่มี HTTPS**
- รหัส Wi-Fi และ MQTT เก็บบน flash **แบบไม่เข้ารหัส**
- ค่าเริ่มต้นชี้ไปที่ **MQTT broker สาธารณะ** ซึ่งใครรู้ topic ก็อ่านข้อมูลและส่งคำสั่งได้ (คำสั่งตั้งค่าถูกปฏิเสธผ่าน MQTT เสมอ
  และการเขียน Modbus ผ่าน MQTT ปิดไว้จนกว่าจะเปิดเอง)
- ไม่มี secure boot นอกเหนือจากขั้นตอนมาตรฐานของ Infineon และไม่มีการอัปเดตเฟิร์มแวร์แบบลงลายเซ็น

อย่าเปิดบอร์ดสู่อินเทอร์เน็ต หรือใช้ควบคุมอุปกรณ์ที่คำสั่งไม่หวังดีอาจก่ออันตรายได้ ถ้าใช้นอกแล็บ: ใช้ broker ที่มี user/password
และ TLS, เอาติ๊ก *accept commands* ออก, ปิดการเขียน Modbus จาก MQTT และแยกบอร์ดไว้ในเครือข่ายเฉพาะ

### เวอร์ชันที่ได้รับการแก้ไข

เฉพาะ release ล่าสุด

### แจ้งช่องโหว่

กรุณา **อย่าเปิด issue สาธารณะ** สำหรับปัญหาความปลอดภัย ใช้ *Report a vulnerability* ของ GitHub (private vulnerability
reporting) ใน repo นี้ หรือติดต่อผู้ดูแลเป็นการส่วนตัว ระบุเวอร์ชันเฟิร์มแวร์ ผู้โจมตีทำอะไรได้ และวิธีทำซ้ำ
เราพยายามตอบภายในสองสัปดาห์
