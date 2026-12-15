# Draft issues for the TESAIoT SDK

**Where to file:** `github.com/tesaiot/tesaiot-pse84-devkit-sdk` → Issues, one issue per section. Offer a pull request
for sections with code once the maintainers agree on the approach. Each draft is written to stand alone.

---

## 1. XIP guard: wait for the NPU before parking the CM55

**Context.** Flash writes (LittleFS) on the CM33 park the CM55 in ITCM, because both cores execute in place from the
same QSPI flash.

**Problem.** Parking stops the CM55 CPU but not the Ethos-U55 NPU. While an inference is running, the NPU keeps
reading model weights from QSPI through XIP. If the CM33 erases or programs a block at that moment, the NPU reads
garbage or the bus stalls.

**Suggestion.** The CM55 should refuse (or delay) parking while an NPU job is in flight, and the CM33 should retry
until the CM55 confirms. In our implementation the CM55 parking handler checks an “NPU busy” flag set around
`mtb_ml_model_run()`, answers “not now”, and the CM33 retries; one frame (~60 ms for YOLOv8n) is the worst-case delay.
Reference: `shared/include/xip_guard.h`, `proj_cm55/app/xip_guard_cm55.c`, `proj_cm33_ns/services/storage.c` in
github.com/myelosoft/cuee-aiot-e84 (Apache-2.0).

---

## 2. BSP: P17.5 starts as a driven-high output while SW6 shorts it to ground

**Problem.** In the KIT_PSE84_AI BSP for the QWA309 base board, P17.5 is configured as a strong-drive output, initial
level high. On the base board, SW6 connects P17.5 directly to ground. Pressing SW6 before the application reconfigures
the pin shorts a driven-high output to ground.

**Current workaround (both projects).** The application reconfigures the pin as an input with pull-up — the TESAIoT
firmware when its page opens, ours immediately after `cybsp_init()`.

**Suggestion.** Configure P17.5 in `design.modus` as a digital input with resistive pull-up (or high-Z) by default,
and let the camera / RS-485 code switch it to an output only when it needs RESET/RE.

---

## 3. Camera: measured fps and line-interrupt priority

**Measured on KIT_PSE84_AI + OV7675 at QVGA:** `CLKRC = 0x04` → 5 fps, `CLKRC = 0x09` → ≈ 2.5 fps.
(Please check the frame rates stated in the camera documentation against these.)

**Line tearing.** The per-line DMA is re-armed in the HREF interrupt; at the default priority (7) the interrupt can wait
behind others and lose a line, visible as horizontal colour streaks. Raising it to priority 0 reduced the streaks
noticeably but did not remove them completely; more appear while the NPU runs (bus contention). A permanent fix is
probably a DMA descriptor chain that re-arms itself without the CPU. Happy to share measurements.

---

## 4. Offer a YOLO-to-Ethos-U55 conversion path with 100 % NPU ops

`tools/vision/pt2fw.py` in github.com/myelosoft/cuee-aiot-e84 converts an Ultralytics `.pt` (YOLOv8/YOLO11 Detect with
the DFL head, or Classify) into a Vela-compiled C array for KIT_PSE84_AI:

1. cut the Detect head at the raw convolutions (DFL, sigmoid and NMS in C on the CM55);
2. split `cv1` of C2f/C3k2 blocks to avoid 18 TRANSPOSE ops that onnx2tf would insert;
3. fold the remaining TRANSPOSEs around CONCAT (bit-identical output);
4. int8 calibration with a resize that is bit-exact with the firmware’s C pre-processing;
5. Vela 4.2 for `ethos-u55-128`, with a report of NPU coverage, size, arena and estimated time.

Results: YOLOv8n 255/255 ops on the NPU, 62 ms per frame measured on the board; YOLOv8n-cls 113/113. If useful for the
SDK’s “add your own model” guide, we can contribute the script (Apache-2.0) or a write-up.

---

## 5. mbed TLS configuration shadowed by sample configs (check first)

With ModusToolbox 3.6 our CM33 build failed with
`MBEDTLS_PLATFORM_TIME_ALT defined, but not all prerequisites` from `check_config.h`, because the sample
configuration files in `wifi-core-freertos-lwip-mbedtls/configs` were found before the project’s own configuration.
We fixed it in the project Makefile by setting `MBEDTLS_CONFIG_FILE` explicitly and adding that folder to `CY_IGNORE`.
**Before filing:** check whether the TESAIoT template builds cleanly with MTB 3.6; if it does, skip this issue.
