# 2. Hardware

[Docs index](README.md) · [ภาษาไทย](../th/02-hardware.md)

## 2.1 The kit

The **TESAIoT Development Kit** is two boards:

- **KIT_PSE84_AI system-on-module** — Infineon PSoC™ Edge E84 (Cortex-M33 secure + Cortex-M33 non-secure +
  Cortex-M55 with Helium, Arm **Ethos-U55-128 NPU** at 400 MHz), CYW55513 Wi-Fi/Bluetooth, external QSPI flash,
  BMI270 IMU, BMM350 magnetometer, DPS368 pressure sensor, SHT40 temperature/humidity sensor, two LEDs and a DVP
  camera connector (OV7675 camera).
- **QWA309 base board** — 4.3" 800×480 MIPI-DSI display with FT5406 touch, four potentiometers, two buttons,
  a PSoC 4000T CapSense controller (two buttons + slider), a 16×8 RGB LED matrix (DFRobot DFR0522), a BGT60TR13C
  60 GHz radar, a PDM microphone, an RS-485 transceiver, CAN, mikroBUS and other headers.

## 2.2 Every device the firmware uses

| Device | What you get | Bus / address | Core |
|---|---|---|---|
| BMI270 IMU | Acceleration m/s² (±8 g), gyro °/s (±2000), temperature, pitch/roll — 50 Hz | SCB0 I2C 0x68 | CM33 |
| BMM350 magnetometer | µT and heading; automatic hard-iron calibration (turn the board a full circle) | I3C 0x15 (SETAASA) | CM33 |
| DPS368 | Pressure hPa, temperature, estimated altitude | SCB0 0x77 | CM33 |
| SHT40 | Temperature °C, humidity % | SCB0 0x44 | CM33 |
| Pots VR1–VR4 | 0–4095 = 0–1800 mV, also as % | Autonomous analog SAR, channels 5, 4, 6, 7 | CM33 |
| Buttons SW5 / SW6 | Pressed / released | P17.7 / P17.5 | CM33 |
| LED1 / LED2 (on the SoM) | On / off / toggle | P10.7 / P10.5 | CM33 |
| CapSense (PSoC 4000T) | BTN0, BTN1, slider (SW1–SW4 with protocol 0x0D/0x0E firmware) | SCB5 0x08 — **needs SW12 ON** | CM55 |
| RGB matrix DFR0522 | Draw pixels, fill, four sensor-driven modes (Pots, Compass, Radar, Sound) | SCB5 0x10 — 5 V through **SW11** | CM55 |
| Radar BGT60TR13C | Energy, motion, presence (200 frames/s); raw range profiles for Edge AI | SCB3 SPI | CM55 |
| PDM microphone | Sound level dBFS (RMS + peak); raw 16 kHz audio for Edge AI | PDM channel 3 | CM55 |
| 4.3" display + FT5406 touch | LVGL 9 software rendering, 800×480 | MIPI-DSI + SCB5 | CM55 |
| OV7675 camera | QVGA 320×240 RGB565, 5 fps (board-measured), only while Vision is started | DVP on P16 + DMA, SCCB on SCB5 0x21, PWDN P17.7 | CM55 |
| Ethos-U55-128 NPU | Image classification and object detection | — | CM55 |
| RS-485 transceiver (ISL3178) | Modbus RTU master, half duplex | SCB7 P13.1/P13.2, RE P17.5, DE P17.7 — **needs SW14 ON** | CM33 |
| CYW55513 | Wi-Fi station + SoftAP | SDIO | CM33 |
| QSPI flash | Code (execute-in-place) + 52 MB LittleFS volume | SMIF | both (see [Storage](10-storage-and-time.md)) |

## 2.3 Switches

| Switch | Set to | Needed for |
|---|---|---|
| **SW11** | ON | 5 V supply of the RGB matrix |
| **SW12** | ON | CapSense controller |
| **SW14** | ON | Connects P17.5 (RE) and P17.7 (DE) to the RS-485 transceiver — only when you use Modbus |

These are the most common reason for “the RGB matrix / CapSense / Modbus does nothing”.

## 2.4 Shared pins — read this before wiring anything

Several base-board functions share the same two pins:

| Pin | Button | Camera | RS-485 (with SW14 ON) |
|---|---|---|---|
| **P17.5** | SW6 | RESET | RE (receiver enable, active low) |
| **P17.7** | SW5 | PWDN | DE (driver enable) |

What the firmware does about it:

- **At boot** the BSP drives P17.5 as an output **high**, but SW6 shorts this pin straight to ground. The firmware
  reconfigures P17.5 as an input with pull-up immediately after `cybsp_init()`, the first lines of `main()`.
- **While the camera runs**, the CM33 drives P17.7 low to power the camera. SW5 then always reads 0, and
  **pressing SW6 resets the camera** (the image freezes; press Stop and Start again). After Stop, both pins return
  to inputs with pull-ups.
- **While Modbus is enabled**, P17.5/P17.7 belong to the RS-485 driver. SW5/SW6 read as “not pressed”, and the
  firmware refuses to start the camera (the web page and the screen tell you why). Disable Modbus to use the camera.
- Camera data pins **P16.x** overlap with CAN (P16.2/P16.3) and the mikroBUS socket. This firmware does not use
  CAN; do not plug in anything that drives those pins while the camera is used.

The pin information comes from the TESAIoT J7 documentation.

## 2.5 Power, USB and serial

- Use the **KitProg3** USB-C port for flashing and for the serial console (115200 8N1).
- After flashing, do a cold power-up (unplug, wait, plug) so the display backlight starts.
- Do not attach a debugger while the board is running; use the `[HB]` heartbeat on the serial console instead.

## 2.6 Not used by this firmware (yet)

Speaker / audio codec, OPTIGA™ Trust M, USB host and device, CAN, Bluetooth LE, mikroBUS add-ons, deep sleep.
See the [roadmap in the README](../../README.md#roadmap).
