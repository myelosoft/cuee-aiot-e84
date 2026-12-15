# Upstream contribution notes

[Docs index](../en/README.md) · [ภาษาไทย](#สรุปภาษาไทย)

This project builds on Infineon’s ModusToolbox libraries and the TESAIoT SDK. While writing it we found bugs and made
improvements that belong upstream. This page lists them, where each should go, and links to a ready-to-file draft.

| # | Finding | Upstream | Type | Draft |
|---|---|---|---|---|
| 1 | `CY_I3C_CONTROLLER_ERR_EVENT` ORs a **status code** (`CY_I3C_CONTROLLER_ERROR_CE0`) instead of the event bit `CY_I3C_CONTROLLER_ERROR_CE0_EVENT`, so the mask contains bit 0x2 = `CY_I3C_CONTROLLER_RD_CMPLT_EVENT`: every successful read looks failed. Present in `mtb-dsl-pse8xxgp` release-v1.2.0 through release-v1.9.0 | Infineon `mtb-dsl-pse8xxgp` (PDL `cy_i3c.h`) | Bug, one-line fix | [infineon-i3c-err-event.md](infineon-i3c-err-event.md) |
| 2 | XIP guard: the CM55 must not park while the Ethos-U55 NPU is running, because the NPU keeps reading weights from QSPI by itself | TESAIoT SDK (XIP guard / LittleFS port) | Robustness | [tesaiot-issues.md#1](tesaiot-issues.md#1-xip-guard-wait-for-the-npu-before-parking-the-cm55) |
| 3 | BSP drives P17.5 as output high at boot while SW6 shorts it to ground | TESAIoT SDK (BSP `design.modus`) | Hardware safety | [tesaiot-issues.md#2](tesaiot-issues.md#2-bsp-p175-starts-as-a-driven-high-output-while-sw6-shorts-it-to-ground) |
| 4 | Camera: measured frame rates per `CLKRC`, HREF interrupt priority 0 reduces line tearing | TESAIoT SDK (camera docs/driver) | Docs + improvement | [tesaiot-issues.md#3](tesaiot-issues.md#3-camera-measured-fps-and-line-interrupt-priority) |
| 5 | `pt2fw.py`: Ultralytics YOLOv8n/-cls → int8 → Vela with **100 % of ops on the NPU** (head cut at raw convs, C2f `cv1` split, TRANSPOSE folding, bit-exact calibration resize) | TESAIoT SDK (“add your own model” docs/tools) | New tool / docs | [tesaiot-issues.md#4](tesaiot-issues.md#4-offer-a-yolo-to-ethos-u55-conversion-path-with-100--npu-ops) |
| 6 | mbed TLS build with ModusToolbox 3.6: sample configs in `wifi-core-freertos-lwip-mbedtls/configs` can shadow the project config (`MBEDTLS_PLATFORM_TIME_ALT ... prerequisites`) | Check first whether the TESAIoT template is affected; if so TESAIoT, otherwise nothing | Build | [tesaiot-issues.md#5](tesaiot-issues.md#5-mbed-tls-configuration-shadowed-by-sample-configs-check-first) |

## How to send them

**Infineon.** Infineon’s GitHub repositories are release mirrors (commits are “Upload … release”), so a pull request is
unlikely to be merged directly. File a GitHub issue on the library repository **and** post the same text on the
[Infineon Developer Community](https://community.infineon.com/) (ModusToolbox / PSoC Edge forum), which is where
Infineon engineers pick up defects. Keep the patch in our `patches/` folder until a fixed release ships.

**TESAIoT.** `github.com/tesaiot/tesaiot-pse84-devkit-sdk` is Apache-2.0 and publishes its own `third_party_patches`.
It has no CONTRIBUTING file, so open issues first, offer a pull request for anything with code, and keep each issue
to one topic. Do not send code that depends on this firmware’s structure; send the minimal fix.

**What stays here.** AI Studio, the rules engine, the Modbus master, the web dashboard and the documentation are
products of this project, not fixes. They stay in this repository under Apache-2.0, where anyone (including TESAIoT)
may reuse them.

---

## สรุปภาษาไทย

เจอ bug และของที่ปรับปรุงได้ซึ่งควรส่งกลับต้นทาง 6 เรื่อง (ตารางข้างบน) แต่ละเรื่องมีร่างข้อความพร้อมส่งอยู่ในไฟล์ที่ลิงก์ไว้
- **Infineon**: เรื่องที่ 1 (มาโคร `CY_I3C_CONTROLLER_ERR_EVENT` ผิด ทำให้การอ่าน I3C ที่สำเร็จถูกนับว่าล้มเหลว — ยังอยู่ถึง release-v1.9.0)
  เปิด issue ที่ GitHub ของไลบรารีและโพสต์ที่ Infineon Developer Community ควบคู่กัน เพราะ repo ของ Infineon เป็น mirror ของ release
- **TESAIoT**: เรื่องที่ 2–5 (และ 6 ถ้าทดสอบแล้วเกิดกับ template ของเขาด้วย) เปิด issue ทีละเรื่อง แล้วเสนอ pull request สำหรับเรื่องที่มีโค้ด
- ฟีเจอร์ของโปรเจกต์นี้ (AI Studio, กฎ, Modbus, เว็บ, เอกสาร) เก็บไว้ที่ repo นี้ภายใต้ Apache-2.0 ใครจะนำไปใช้ก็ได้
