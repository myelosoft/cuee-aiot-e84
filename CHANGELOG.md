# Changelog

All notable changes to this project. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/)
and the project uses [semantic versioning](https://semver.org/).

Status marks: **board** = confirmed on real hardware · **PC** = tested with the host test suite, mocks or simulators only.

> When a release says **“run `bash tools/setup.sh` again”**, it added a library: run setup once after updating.

## [1.5.0] — 2026-12

### Added
- **Modbus RTU master over RS-485** on the base-board transceiver (SCB7, RE P17.5, DE P17.7, SW14), without the CAN
  transceiver that clashes with the camera pins. Up to 16 points (FC 1–4; `u16 s16 u32 s32 f32`, word-swapped
  variants, bits), writes (FC 5/6/16), *+ XY-MD02* preset, echo check that proves SW14 is on, single-request, scan and
  traffic tools on the web page. **PC**
- Modbus values in telemetry (`mb`), rule variables `mb1`–`mb8` and the *Modbus write* rule action. **PC**
- Pin ownership between buttons, camera and RS-485: the camera is refused while Modbus is enabled, with a message on
  the web page and the LCD. **PC**
- First public release on GitHub: bilingual documentation (`docs/en`, `docs/th`), README in English and Thai,
  licence and notice, contributing guide, security policy, issue and pull-request templates, GitHub Actions running
  the host tests, and upstream contribution notes (`docs/upstream`).
- Guides for beginners and teachers: *Learning and teaching* (where to start by role, 12 labs, running a class,
  project ideas, research uses, citing), a *Glossary*, ModusToolbox installation steps and “try it without a board”
  in *Getting started*. The dashboard mock server now starts with no arguments (`--port`, `--help`).
- Project website (https://myelosoft.github.io/cuee-aiot-e84/): landing page with an interactive board tour from real photos, a live demo
  of the real dashboard against an in-browser simulated board, and a searchable Thai/English docs site (Material for
  MkDocs), built by `tools/build_site.py` and published by `.github/workflows/pages.yml`.
- *Advanced development* guide for developers who fork the project: identity checklist, design invariants, memory
  and timing budgets, debugging, library upgrades, porting, roadmap starting points and product hardening.
- Licence housekeeping: SPDX headers on project sources, full BSD-3 text for the BMI270 data, change notices on the
  modified camera driver, `docs/THIRD_PARTY_NOTICES.md` in release packages, *Binary releases* notes in
  `docs/CREDITS.md`.

### Fixed
- Out-of-date comments in `proj_cm33_ns/app_config.h` that said Wi-Fi and MQTT settings were kept in RAM only
  (they are saved to flash since 1.3.0).

## 1.4.0 — 2026-12

### Added
- **Edge AI Studio** on the web page: record motion (IMU), sound (microphone) or radar samples, train a small dense
  network in the browser, test, deploy to the board, live results; dataset export/import; `.cai` model download.
  Models run on the CM55 every 0.5 s and are saved to flash. **PC**
- AI results in telemetry, the `<base>/ai` topic, rule variables, Home Assistant sensors, the Node-RED dashboard and
  the LCD Home page. **PC**
- `tools/ai/cuee_ai.py` (train / eval / deploy / capture with numpy) and a C ↔ JavaScript ↔ Python parity test.

### Changed
- IMU sampling raised to 50 Hz (needed by the motion model).
- Web page served gzipped: 89 KB → 29 KB.

## 1.3.0

> Run `bash tools/setup.sh` again (adds the `serial-memory` library).

### Added
- **Settings saved to flash**: LittleFS (52 MB) on the QSPI flash with an XIP guard that parks the CM55 in ITCM during
  writes and refuses while the NPU is busy. Wi-Fi, MQTT (+CA), time and rules survive power cycles. **PC**
- **NTP clock** (SNTP → RTC, time zone on the web page), `time`/`ts` in telemetry, TLS certificate dates checked. **PC**
- **Automation rules**: 16 rules on the board, rule builder and examples on the web page. **PC**
- **Thai text on the LCD** (Sarabun 16/20 px); LCD messages up to 95 bytes, never cut mid-character. **PC**
- **Node-RED flow pack** (basic + Dashboard 2.0), `tools/mqtt_board_sim.py`, `tools/make_release.sh`. **PC**

### Fixed
- `sizeof(pointer)` when reloading saved settings.

## 1.2.0

> Run `bash tools/setup.sh` again (adds the `mqtt` library).

### Added
- **MQTT client** (TCP/TLS) with an MQTT card on the web page, status on the LCD, telemetry, vision results, remote
  commands and Home Assistant discovery. **PC**

### Fixed
- Long API parameters (e.g. LCD messages with special characters) were cut in the middle of `%xx` escapes. **PC**

## 1.1.x and earlier

### Added
- Every on-board sensor, LCD + touch with six pages and QR codes, web dashboard, Wi-Fi station + SoftAP setup,
  Vision (YOLOv8n detection and YOLOv8n-cls classification on the Ethos-U55), `tools/vision/pt2fw.py`. **board**
- `tools/setup.sh`: one-time `getlibs` for the three cores + library patches. **board**

### Fixed
- CM33_NS build error with mbed TLS (`MBEDTLS_PLATFORM_TIME_ALT ... prerequisites`): the Makefile forces the full
  mbed TLS configuration and ignores the sample configs in `wifi-core-.../configs`. **board**
- Compass showed `--`: the PDL macro `CY_I3C_CONTROLLER_ERR_EVENT` contains a status code that overlaps the
  “read complete” bit; replaced with an explicit error mask. **board**
- Camera line tearing reduced by raising the HREF interrupt priority to 0 (`CUEE_CAM_IRQ_PRIO`). **board** (some
  streaks remain)
- Documented camera frame rates corrected to measured values (`CLKRC 0x04` = 5 fps, `0x09` ≈ 2.5 fps).
- `mqtt_event()` declared in a header (GCC 14 treats implicit declarations as errors).

[1.5.0]: https://github.com/myelosoft/cuee-aiot-e84/releases/tag/v1.5.0
