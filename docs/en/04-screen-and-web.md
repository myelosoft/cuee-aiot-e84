# 4. Screen and web dashboard

[Docs index](README.md) · [ภาษาไทย](../th/04-screen-and-web.md)

The board has two user interfaces that show the same data and accept the same commands: the touchscreen and
the web dashboard. A third, the serial console, is for diagnostics.

## 4.1 The touchscreen (LCD)

![LCD pages](../images/lcd_pages.png)

Tap the tabs on the left to switch pages.

| Page | What it shows / does |
|---|---|
| **Home** | Key readings, a QR code (setup network in Setup mode, dashboard address once connected), MQTT status in the bottom-right corner, the Edge AI strip (latest label and confidence for motion, sound and radar) |
| **Motion** | Live accelerometer/gyro plots, pitch and roll, compass heading, *Calibrate compass* |
| **Env** | Temperature, humidity, pressure, altitude, with history graphs |
| **Board** | Potentiometers, buttons, CapSense, LED switches, RGB matrix mode and colour |
| **Wi-Fi** | Scan and join (on-screen keyboard), SoftAP on/off, IP address, MQTT on/off switch |
| **Vision** | Camera image (scaled 1.5×), detection boxes or top-5 classes, NPU time, inferences/s, camera fps, Mirror/Flip |

![Home page with Edge AI](../images/lcd_home_ai.png)

- The UI is LVGL 9 with software rendering at 800×480.
- Messages (“toasts”) and Wi-Fi names may be in **Thai**: the Sarabun font is built in (16 and 20 px), Latin from
  Montserrat. A toast can hold up to 95 bytes (about 31 Thai characters) and is never cut in the middle of a character.
- The page can be changed from the web page, an MQTT command or an automation rule.

![Thai text on the LCD](../images/lcd_thai.png)

## 4.2 The web dashboard

![Web dashboard](../images/web_dashboard.png)

Open `http://<board-ip>/` (or `http://192.168.10.1/` on the setup network) in any browser. Nothing to install,
and it works without internet: the page is embedded in the firmware and served gzipped (about 32 KB).

| Card | Contents |
|---|---|
| **Vision** | Start/stop, Classify/Detect, threshold, 160×120 live image with boxes, top-5, NPU timing, image options |
| **Motion** | Acceleration and gyro with plots, pitch/roll |
| **Compass** | Heading dial, µT, calibration state and *Calibrate* |
| **Environment** | Temperature, humidity, pressure, altitude |
| **Radar** | Presence, motion and energy with a plot |
| **Microphone** | Sound level (RMS and peak dBFS) |
| **QWA309 base board** | Pots, SW5/SW6, CapSense buttons and slider |
| **Controls** | LED1/LED2, LCD page, “Message to the LCD” (Thai allowed) |
| **RGB matrix 16×8** | Mode (Manual, Pots, Compass, Radar, Sound), fill colour, clear, draw pixel by pixel |
| **Wi-Fi** | Status, scan, join, SoftAP, *Forget saved* |
| **MQTT** | Broker presets, host/port/security/user/password, client id, topic prefix, interval, Home Assistant, accept commands, own CA, ready-made `mosquitto_sub` command — see [MQTT](07-mqtt.md) |
| **AI Studio** | Collect, train, test and deploy Edge AI models — see [Edge AI](06-edge-ai.md) |
| **Automation rules** | Examples, rule builder, live rule status — see [Rules](09-rules.md) |
| **Modbus RTU** | Port, points, values, tools — see [Modbus](08-modbus.md) |
| **Time & storage** | Clock, NTP server, time zone, flash status, saved files, *Reset settings*, *Format flash* — see [Storage and time](10-storage-and-time.md) |
| **System** | Firmware version, CM33 heap (free/minimum), LCD fps, IMU temperature, HTTP request count, MAC address |

> **Security:** the dashboard has no login and no HTTPS. Use it on a lab or classroom network, not on the open
> internet. See [SECURITY.md](../../SECURITY.md).

## 4.3 Wi-Fi and the setup network (SoftAP)

![Setup mode on the LCD](../images/lcd_setup_mode.png)

- With no saved network, or when the saved network cannot be joined, the board starts the **setup network**
  `CUEE-E84-xxxx` (last four hex digits of the MAC), password `cuee1234`, address `192.168.10.1`, channel 6.
- Joining a router stops the setup network while the radio retunes (one radio, one channel). If the join fails,
  the setup network comes back by itself.
- You can switch the setup network on by hand (screen or web); it then shares the router’s channel.
- After a successful join the network is saved to flash (`/cuee/wifi.cfg`). *Forget saved* on the Wi-Fi card
  removes it.
- Defaults live in `proj_cm33_ns/app_config.h` (`WIFI_AP_*`, `WIFI_STA_*`).

## 4.4 The serial console

115200 8N1 on the KitProg3 port. Useful lines:

| Prefix | Meaning |
|---|---|
| `[HB]` | Every 10 s: uptime, tasks, heap, sensor bitmap, CM55 state, IP, MQTT state |
| `[SENS]`, `[BMM350]` | Sensor bring-up |
| `[NET]` | Wi-Fi and SoftAP |
| `[MQTT]` | Broker connection and errors |
| `[FS]`, `[CFG]` | File system and saved settings |
| `[NTP]` | Time synchronisation |
| `[RULE]` | A rule fired |
| `[MB]` | Modbus port status |
| `[AI]` | Edge AI models loaded / restored |
| `[BOOT]` | Start-up steps and fatal errors |

When you report a problem, include the lines from boot until the problem appears.
