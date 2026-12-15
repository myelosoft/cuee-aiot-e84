# Credits and licences

This firmware is new application code, developed in-house, and it stands on
open work by others. From the TESAIoT SDK it reuses the open-source parts listed
below, with thanks; the firmware's runtime, inter-core messaging and user
interface are its own.

| What | From | Licence |
|---|---|---|
| Board support package (`bsps/TARGET_KIT_PSE84_AI`, design.modus + generated config for the QWA309 base board) | TESAIoT SDK `bento-firmware-template-mtb-only`, based on Infineon KIT_PSE84_AI BSP | Infineon BSP licence / Apache-2.0 |
| GCC/LLVM linker scripts in the BSP | Infineon TARGET_KIT_PSE84_AI `release-v1.2.0` (stock, replacing TESAIoT's app-specific ones) | Infineon BSP licence |
| `proj_cm33_s` (secure boot hand-off) | TESAIoT template = stock Infineon flow | Apache-2.0 |
| `configs/boot_with_extended_boot.json` | TESAIoT template / Infineon | Apache-2.0 |
| `patches/` (GFX wait bound, IRQ flag race, SoftAP DHCP DNS option) | TESAIoT SDK `third_party_patches` | Apache-2.0 |
| `proj_cm33_ns/drivers/bmi270_config_data.h` | Bosch Sensortec BMI270 SensorAPI | BSD-3-Clause |
| `proj_cm55/radar/bgt60_platform_bounded.c` | Infineon sensor-xensiv-bgt60trxx, bounded-wait fix by TESAIoT | Apache-2.0 |
| `proj_cm55/radar/radar_settings.h` (BGT60TR13C register preset) | Infineon DEEPCRAFT radar example via TESAIoT | Infineon |
| `proj_cm55/display/gfxss_config.c` values | TESAIoT SDK `gfxss_config.c`, Infineon LVGL demo | Apache-2.0 / Infineon |
| Sensor bring-up details (I2C bus recovery, BMM350 over I3C with SETAASA, DPS368 temperature fix, CapSense frame format, RGB-matrix 5-byte writes, pot channel order, P17.5 hazard) | Learned from the TESAIoT SDK sources and its J7 chapter | Apache-2.0 |
| Display bring-up sequence, LVGL port pattern | Infineon `mtb-example-psoc-edge-gfx-lvgl-demo` | Infineon |
| SDIO / Wi-Fi bring-up | Infineon PSoC Edge Wi-Fi code examples | Infineon |
| `proj_cm55/vision/camera/` (OV7675 DVP driver; CUEE changed only the resolution to QVGA and the CLKRC default) | Infineon `camera-dvp-ov7675`, image-quality register table and cache fixes by TESAIoT | Apache-2.0 |
| Vision approach (DVP double buffer, `.cy_sharedmem` line buffer, ml-middleware + Ethos-U55 usage) | Infineon `mtb-example-psoc-edge-ml-deepcraft-deploy-vision`, `-ml-profiler` | Infineon |
| `proj_cm55/vision/models/model_det.c`, `model_cls.c` (YOLOv8n, YOLOv8n-cls weights and COCO / ImageNet class names), converted by `tools/vision/pt2fw.py` | Ultralytics `yolov8n.pt`, `yolov8n-cls.pt` (github.com/ultralytics/assets) | **AGPL-3.0** (or Ultralytics Enterprise licence) |
| Model toolchain used by `tools/vision/pt2fw.py` (not shipped) | Ultralytics, PyTorch, onnx2tf, TensorFlow/LiteRT, Arm Vela 4.2 | AGPL-3.0 / BSD / MIT / Apache-2.0 |
| Calibration images (downloaded at conversion time, not shipped) | COCO128 subset via Ultralytics assets | CC BY 4.0 (COCO) |
| ml-middleware, ml-tflite-micro (TensorFlow Lite Micro + Ethos-U driver) | Infineon, fetched by `make getlibs` | Infineon / Apache-2.0 |
| MQTT client: `mqtt` 4.7.0, `aws-iot-device-sdk-port` 2.7.0 (fetched by `make getlibs`, not shipped) | Infineon | Cypress (Infineon) EULA |
| coreMQTT (inside `aws-iot-device-sdk-embedded-C` 202103.00, fetched by `make getlibs`) | Amazon / FreeRTOS | MIT |
| `proj_cm33_ns/services/mqtt_ca_bundle.c` (ISRG Root X1/X2, DigiCert Global Root CA/G2, Amazon Root CA 1) | Mozilla CA store via certifi (Global Root CA from certifi 2024.8.30) | MPL-2.0 (certificate data, public) |
| MQTT integration and Home Assistant discovery layout | written for this project; `CY_MQTT_EVENT_THREAD_STACK_SIZE` choice informed by the TESAIoT SDK Makefile | Apache-2.0 |
| `proj_cm33_ns/third_party/littlefs/` (LittleFS v2.11.2, unmodified) | littlefs-project/littlefs | BSD-3-Clause (`LICENSE.md` beside it) |
| XIP guard idea and handshake shape (`shared/include/xip_guard.h`, `proj_cm55/app/xip_guard_cm55.c`), LittleFS volume placement and geometry (QSPI 0x00C00000, 208 × 256 KB) | TESAIoT SDK `ipc_xip_guard.h` / LittleFS port; re-implemented here, plus the NPU-busy refusal | Apache-2.0 |
| `serial-memory` 3.1.0 (fetched by `make getlibs`) | Infineon | Infineon |
| `proj_cm55/app/fonts/cuee_thai_16.c`, `cuee_thai_20.c` (Thai glyphs U+0E01–0E5B, generated with lv_font_conv 1.5.2) | Sarabun by Cadson Demak (Google Fonts) | SIL Open Font License 1.1 (`Sarabun-OFL.txt` beside them) |
| Test photo in `docs/images/lcd_vision.png`, `lcd_pages.png` (faces blurred) | Ultralytics `bus.jpg` (github.com/ultralytics/ultralytics) | AGPL-3.0 |
| Board photos in `site/assets/photos/` (screen content composited from firmware screenshots) | taken by the author for this project | Apache-2.0 (as this repository); TESA and Infineon logos printed on the board are their trademarks |
| Web fonts in `site/assets/fonts/` (subsets, WOFF2) | Inter (The Inter Project Authors), Sarabun (Cadson Demak) | SIL Open Font License 1.1 (`Inter-OFL.txt`, `Sarabun-OFL.txt` beside them) |
| Docs site theme (assets served on the website, not in the firmware) | Material for MkDocs, MkDocs | MIT / BSD-2-Clause |
| Node-RED flows (`tools/node-red/`) | written for this project; run on Node-RED (Apache-2.0) and FlowFuse Dashboard 2.0 (Apache-2.0) | Apache-2.0 |
| Libraries fetched by `make getlibs` | Infineon (PDL/HAL, WHD, WCM, lwIP glue, display/touch/radar drivers), FreeRTOS, lwIP, mbed TLS, LVGL 9.5 | their own licences |

The TESAIoT Apache-2.0 licence text is in `docs/LICENSE-TESAIoT-Apache-2.0.txt`.
Everything else in this repository (application code, web page, LCD UI,
shared-memory protocol, vision pipeline, conversion script, docs) was written for
"AIoT PSoC Edge E84 by NKR ESID CUEE" and is offered under Apache-2.0 so it mixes
freely with the sources above; change the licence if your organisation needs another.

**Note on the bundled models:** a firmware image that contains the YOLOv8 weights
is subject to AGPL-3.0 when you distribute it. Keep the source (this repository)
available to recipients, buy an Ultralytics licence, or replace the models.

## Binary releases

This repository is source. A built image (`app_combined.hex`, the `dist/` zip) is a different thing: it also contains
the libraries that `make getlibs` fetches, and several of those are licensed only under the Infineon End User License
Agreement (for example `wifi-host-driver`, `wifi-connection-manager`, `wifi-core-freertos-lwip-mbedtls`,
`secure-sockets`, `mqtt`, `aws-iot-device-sdk-port`, `connectivity-utilities`, `lwip-freertos-integration`,
`lwip-network-interface-integration`, `wpa3-external-supplicant`, `mtb-srf`, `wifi-resources`). That agreement allows
binary distribution of firmware "only when installed onto an Infineon hardware product" and asks for an end-user
licence with liability and reverse-engineering terms. It also cannot be combined with AGPL-3.0 terms, which cover the
bundled YOLOv8 models.

Before attaching a `.hex` to a GitHub release, therefore:

1. build it with models you may combine with Infineon code (`VISION_MODELS=` with your own non-AGPL models, or none),
2. include `LICENSE`, `NOTICE` and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) (`make_release.sh` does), and
3. confirm the Infineon terms for publishing a prebuilt image (for example through TESA or Infineon support).

Until then, publish the source only; anyone with ModusToolbox can build the image themselves. This is a summary, not
legal advice.
