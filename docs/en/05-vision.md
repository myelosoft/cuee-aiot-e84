# 5. Vision — camera + NPU

[Docs index](README.md) · [ภาษาไทย](../th/05-vision.md)

![Vision on the LCD](../images/lcd_vision.png)

*Rendered on a PC with the board’s model and decoder; timings are simulated (measured on the board: about 62 ms
per YOLOv8n frame, camera 5 fps). Test photo: Ultralytics `bus.jpg` (AGPL-3.0), faces blurred.*

The OV7675 camera feeds the Arm Ethos-U55 NPU, which runs **YOLOv8n** (object detection, 80 COCO classes) or
**YOLOv8n-cls** (image classification, 1000 ImageNet classes). Every layer of both networks runs on the NPU.

## 5.1 Using it

1. Screen → **Vision** tab → *Start* (or the **Vision** card on the web page).
2. Choose *Classify* or *Detect*.
3. The first *Start* freezes the screen for about half a second while ~100 camera registers are written over I2C.

Results:

- **Screen:** boxes with class name and % (detection) or a large top-1 with a top-5 list (classification); a status
  bar with NPU time, inferences per second and camera fps.
- **Web:** a 160×120 preview every ~200 ms with the same boxes, the top-5 list and the timings.
- **Elsewhere:** the `<base>/vision` MQTT topic, the rule variables `vision_top`, `vision_score`, `vision_objects`,
  and `GET /api/vision`.

Image options (screen and web): *Mirror* / *Flip* (camera MVFP register), *R⇄B* / *Bytes* (if colours look wrong),
and the detection threshold.

![Vision on the web](../images/web_vision.png)

## 5.2 The models and their numbers

| | Classification | Object detection |
|---|---|---|
| Model shipped | YOLOv8n-cls (ImageNet, 1000 classes) | YOLOv8n (COCO, 80 classes) |
| Network input | 160×160, centre square crop | 256×192, whole 320×240 frame scaled (4:3, no padding) |
| Size after Vela | 2.43 MB | 2.84 MB |
| Ops on the NPU | 113/113 (100 %) | 255/255 (100 %) |
| NPU time, Vela estimate at 400 MHz | ~17 ms | ~30 ms |
| NPU time **measured on the board** (weights read from QSPI via XIP) | — | **62 ms**; 5.2 inferences/s including pre/post |
| int8 on the board vs float `.pt` on a PC (COCO128, 128 images) | top-1 agrees 71 %; float top-1 is in int8 top-5 97 % | finds 92 % of the float boxes (IoU > 0.5, same class), precision 97 % |

## 5.3 How the conversion keeps 100 % on the NPU

`tools/vision/pt2fw.py` converts an Ultralytics `.pt` into `proj_cm55/vision/models/model_<det|cls>.c`:

1. **Cut the Detect head at the raw convolutions** (64 box-logit channels + class logits per scale). DFL, sigmoid and
   NMS run in C on the CM55 (`vision_post.c`), so boxes and scores never share one int8 tensor.
2. **Split the `cv1` of every C2f/C3k2 block** into two convolutions. Otherwise onnx2tf inserts 18 TRANSPOSE ops the
   NPU cannot run.
3. **Fold the remaining TRANSPOSEs** around CONCAT in the `.tflite` (checked: not a single LSB changes).
4. **Quantise to int8** (input and output) with calibration images resized **bit-exactly like the firmware**
   (C box filter in `vision_pre.c` ↔ numpy in `pt2fw.py`).
5. **Compile with Vela 4.2** for `ethos-u55-128` and write the C array plus a JSON report.

YOLO11n (detect) was also tried: it converts, 374/383 ops land on the NPU (9 TRANSPOSEs in the C2PSA attention
block fall back to the CM55 on tiny 6×8 tensors), ~29 ms estimated, 2.47 MB. YOLOv8n ships because it is 100 % NPU.

## 5.4 Bring your own model

```bash
python3 -m venv ~/venv-vision && . ~/venv-vision/bin/activate
pip install -r tools/vision/requirements.txt          # once, ~6 GB with torch + tensorflow

# detection (default input 256x192) — overwrites proj_cm55/vision/models/model_det.c
python3 tools/vision/pt2fw.py runs/detect/train/weights/best.pt --calib path/to/your/images/

# classification (default input 160x160) — overwrites model_cls.c
python3 tools/vision/pt2fw.py runs/classify/train/weights/best.pt --imgsz 224 224 --calib path/to/images/
```

Then build and flash as usual. Class names from the `.pt` are embedded. The script prints a report (ops on the NPU,
size, tensor arena, estimated time) and saves it to `model_<slot>.json`.

- Supported: Ultralytics **Detect** (YOLOv8 / YOLO11 with the DFL Detect head) and **Classify**. Input sizes must
  be multiples of 32, at most 320×320 (`VISION_MAX_IN_W/H`).
- `--calib`: 100–300 images like the ones you will see in use. Without it the script downloads COCO128.
- Ops that fall back to the CPU still run (TFLM on the CM55), just slower.
- **Flash budget:** the CM55 region is 6 MB; code uses ~0.6 MB and the two shipped models 5.3 MB. If your model is
  larger, build only the slot you use: `make build VISION_MODELS=det` (or `cls`). Buttons for a missing slot are
  disabled automatically.
- The tensor arena is allocated from the CM55 heap for the largest model (~455 KB for YOLOv8n).

## 5.5 Camera pins and switches

- The OV7675 plugs into the SoM camera connector (DVP ribbon).
- **P17.7 = SW5 = camera PWDN** and **P17.5 = SW6 = camera RESET** — see [shared pins](02-hardware.md#24-shared-pins--read-this-before-wiring-anything).
  While the camera runs, SW5 reads 0 and pressing SW6 resets the camera.
- The camera cannot run while Modbus is enabled (same pins). The firmware refuses and tells you why.
- Camera data on P16.x overlaps CAN and mikroBUS: do not plug in anything that drives those pins.
- SCCB (camera I2C) is on SCB5 with touch/CapSense/RGB, so it is driven only from the GFX task.
- The driver in `proj_cm55/vision/camera/` is Infineon’s, with TESAIoT’s image-quality tuning (Apache-2.0),
  set to QVGA 320×240 to match the DMA set-up in the BSP, 5 fps (`CUEE_CAM_CLKRC=0x04`).

### Horizontal colour streaks (known issue)

The per-line DMA is re-armed in the HREF interrupt; if that interrupt is late, a line is damaged. The interrupt
priority is already 0 (highest). If you still see streaks: (1) compare Classify and Detect — more streaks in Detect
means the NPU competes with the DMA for the bus; (2) build with `CUEE_CAM_CLKRC=0x09` (~2.5 fps). Detection and
classification still work with the streaks. A permanent fix would move the re-arm into a DMA descriptor chain.

## 5.6 Model licence

The shipped YOLOv8n / YOLOv8n-cls weights and the Ultralytics library are **AGPL-3.0**. Fine for learning, research
and internal use, but if you **distribute firmware** containing these models (or models trained from them) you must
meet the AGPL-3.0 obligations (in short: give recipients the corresponding source, e.g. a link to this repository
and your changes), or buy an Ultralytics Enterprise licence, or train a differently licensed architecture
(e.g. MobileNet). This is a summary, not legal advice — read the licence or ask your legal office.
A built image also contains Infineon libraries under the Infineon EULA, which does not fit AGPL-3.0 terms; see
[Binary releases](../CREDITS.md#binary-releases) before you publish a `.hex` that includes these models.

The firmware side (`vision_pre.c`, `vision_post.c`, `vision.c`) does not depend on Ultralytics, but `pt2fw.py` only
accepts Ultralytics `.pt` files; for other models, use its functions as a template for export → int8 → Vela → C array.
