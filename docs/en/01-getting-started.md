# 1. Getting started

[Docs index](README.md) · [ภาษาไทย](../th/01-getting-started.md)

This guide takes you from a fresh download to a board showing live data on your phone. Allow about an hour the
first time (most of it is installing and downloading); after that, a rebuild takes a few minutes.

> **No board yet, or no ModusToolbox?** You can explore the whole web dashboard on your PC in one minute:
> [1.10 Try it without a board](#110-try-it-without-a-board).
> **Teachers** preparing a class set of boards: see [Learning and teaching](17-learning-and-teaching.md#174-running-a-class).
> Unfamiliar words are explained in the [Glossary](18-glossary.md).

## 1.1 What you need

| Item | Notes |
|---|---|
| TESAIoT Development Kit | KIT_PSE84_AI system-on-module on the QWA309 base board, OV7675 camera optional |
| USB-C cable | Plug into the **KitProg3** port — it is both the programmer and the serial console |
| ModusToolbox **3.6** | The BSP is tested with 3.6. Another version can be forced with `CUEE_MTB_VERSION=x.y`, at your own risk |
| A shell | Windows: **modus-shell** (Start menu → search “modus-shell”). Linux/macOS: any terminal; macOS needs bash ≥ 4 from Homebrew |
| Disk space | About 2 GB for the shared libraries (`mtb_shared/`) |
| Optional | A phone (for Wi-Fi setup), a serial terminal (115200 8N1), a router with internet (for MQTT and NTP) |

### Installing ModusToolbox (once per computer, 30–60 minutes)

1. Download **ModusToolbox Setup** from Infineon’s ModusToolbox page and run it. Some packages ask you to sign in
   with a free Infineon account.
2. Install these packages: **ModusToolbox Tools Package 3.6**, **Arm GNU Toolchain (GCC)**, **Edge Protect Security
   Suite** and **Programming Tools**. An IDE (Eclipse or VS Code) is optional: this project is built from the
   command line.
3. Windows: open **modus-shell** from the Start menu and type `make --version`. If it prints *GNU Make*, you are
   ready. Every command in these guides is typed in this window.

> Keep the project in a short path **without spaces or Thai letters**, e.g. `C:\mtb\cuee-aiot-e84`. Spaces in the
> path are the most common reason a first build fails.

## 1.2 Get the source

```bash
git clone https://github.com/myelosoft/cuee-aiot-e84.git
cd cuee-aiot-e84
```

No `git`? On the GitHub page press **Code → Download ZIP** and unpack it (see the path tip above).
Either way, the folder that **contains** the project becomes the
ModusToolbox workspace, and `mtb_shared/` is created next to the project:

```
Downloads/
  cuee-aiot-e84/   ← this project
  mtb_shared/      ← created by setup
```

> In modus-shell, `C:\Users\me\Downloads` is `/cygdrive/c/Users/me/Downloads`.
> Tip: type `cd ` and drag the folder from Explorer into the window.

## 1.3 First time only — setup

```bash
bash tools/setup.sh
```

The script runs `make getlibs` for all three cores and applies the library patches in `patches/`.
It takes 5–15 minutes depending on your connection and must end with **`Setup done.`**
It is safe to run again; run it again whenever a release adds a library (the [changelog](../../CHANGELOG.md) says so).

## 1.4 Every time — build and flash

```bash
make build -j8 CUEE_WIFI_COUNTRY=WHD_COUNTRY_THAILAND
make program
```

- **How do I know it worked?** The build ends with no `error:` lines and `build/app_combined.hex` exists
  (`ls build/app_combined.hex`). `make program` ends without errors and the board restarts.
- `-j8` means “compile 8 files at once”; use `-j4` on a slower laptop.
- The first build takes several minutes because the two Vision models are large C arrays (~15 MB each).
  Later builds only recompile what changed.
- `CUEE_WIFI_COUNTRY=WHD_COUNTRY_THAILAND` lets the board see routers on channels 12–13. Without it the
  firmware builds with the US country code (what TESAIoT tested).
- **After `make program`, unplug the USB cable, count to ten and plug it back in.** The display backlight needs a
  cold power-up; after a debugger-only reset the screen stays dark although the firmware runs.
- Never flash with `openocd` directly: the image spans the external QSPI flash; use `make program`
  (or the ModusToolbox Programmer with the combined hex).

### If `make program` cannot find the board

Update the KitProg3 firmware with `fw-loader`, which lives in the ModusToolbox **Programming Tools**, not in `tools_3.6`:

```bash
FWL=/cygdrive/c/Infineon/Tools/ModusToolboxProgtools-1.9/fw-loader/bin/fw-loader.exe
"$FWL" --device-list     # must list a KitProg3
"$FWL" --update-kp3      # then unplug and replug USB
```

If your folder is not `-1.9`, look in `C:\Infineon\Tools\`.

## 1.5 First boot

1. Open a serial terminal at **115200 8N1** on the KitProg3 COM port. You should see lines like:

   ```
   [SENS] I2C 1.8V bus: 0x44 0x68 0x77
   [BMM350] ready (chip ID 0x33, 25 Hz, avg 4)
   [FS] mounted
   [NET] SoftAP "CUEE-E84-1A2B" (ch 6) up, password "cuee1234", http://192.168.10.1/
   [HB] t=30s tasks=NN heap_free=NNNNN sensors=0x3f cm55=ok ip=- mqtt=off (SoftAP up: http://192.168.10.1/)
   ```

   The `[HB]` heartbeat repeats every 10 seconds and is the quickest health check.
2. With no Wi-Fi saved, the board starts in **Setup mode** and the LCD Home page shows a QR code.
   Scan it with your phone to join `CUEE-E84-xxxx` (password `cuee1234`), then open **http://192.168.10.1/**.
3. On the **Wi-Fi** card press *Scan*, pick your network, type the password and press *Join*.
   (Or on the screen: Wi-Fi page → *Scan* → tap a name → type with the on-screen keyboard.)
4. While joining, the setup network disappears for a moment (one radio, one channel).
   On success the screen shows the new IP address and a new QR code: switch your phone back to your normal
   Wi-Fi and scan it. If joining fails, the setup network comes back by itself.

The Wi-Fi credentials are saved to flash after a successful join, so the board reconnects on every boot.
To pre-load a network at build time instead, set `WIFI_STA_SSID` and `WIFI_STA_PASSWORD` in
`proj_cm33_ns/app_config.h` (a saved network wins over these values; *Forget saved* brings them back).

## 1.6 What to try next

- Tilt the board, turn it a full circle (the compass calibrates itself), wave at the radar, clap, turn a pot —
  watch the [web dashboard](04-screen-and-web.md) follow.
- Start the camera: screen → **Vision** → *Start* → *Detect* ([Vision](05-vision.md)).
- Teach the board a gesture in **AI Studio** ([Edge AI](06-edge-ai.md)).
- Press the **Mosquitto** preset on the MQTT card and watch the data from a PC ([MQTT](07-mqtt.md)).

## 1.7 Updating to a new release

1. `git pull` (or unzip the new release **over** the old folder, choosing *Replace all*). `mtb_shared/` is reused.
2. If the release adds libraries, or the build complains about a missing library, run `bash tools/setup.sh` once.
3. `make build -j8 CUEE_WIFI_COUNTRY=WHD_COUNTRY_THAILAND`, then `make program`.
4. If you changed a build option and nothing changed, run `make clean` and build again.

Settings saved on the flash survive firmware updates.

## 1.8 Build options

Append any of these to `make build`, several at once if you like:

| Option | Meaning |
|---|---|
| `CUEE_WIFI_COUNTRY=WHD_COUNTRY_THAILAND` | Wi-Fi country code (default US). TH enables channels 12–13 |
| `VISION_MODELS=det` / `cls` / `"cls det"` | Which Vision models are embedded in the CM55 image (default both). One model frees ~2.5 MB of CM55 flash |
| `CUEE_CAM_CLKRC=0x09` | Halve the camera clock (~2.5 fps) if the image shows colour streaks (default `0x04` = 5 fps) |
| `CUEE_CAM_IRQ_PRIO=0` | Priority of the camera line interrupt (0 = highest, default) |
| `CONFIG=Debug` | Debug build (`-Og`). If the CM55 image overflows 6 MB, combine with `VISION_MODELS=det` |
| `CUEE_WORKSPACE=/path` | Where `mtb_shared/` is, if it is not next to the project |
| `CUEE_MTB_VERSION=x.y` | Use a ModusToolbox version other than 3.6 (untested) |

## 1.9 Making a release package

```bash
./tools/make_release.sh            # uses the build you already have
./tools/make_release.sh --build    # builds first
```

Output: `dist/cuee-e84-v<version>/` and a `.zip` with the flashable hex, ELF files for debugging, the Node-RED
flows, the PC tools, the README and `SHA256SUMS`.

The image contains Infineon libraries: flash it onto your own boards freely, but read
[Binary releases](../CREDITS.md#binary-releases) before sharing the `.hex` file itself outside your lab.

## 1.10 Try it without a board

Quickest: open the [live demo](https://myelosoft.github.io/cuee-aiot-e84/demo/) — the same page, in your browser, nothing to install.

The mock server is a fake board that serves the real web page with moving test data. Every card works, including
AI Studio, rules and Modbus. You only need Python 3 — no board, no ModusToolbox, no extra packages.

```bash
python3 tools/dashboard_mock_server.py
# then open http://127.0.0.1:8765/ in your browser (Ctrl+C to stop)
```

On Windows without modus-shell: install Python 3 from python.org (tick *Add python.exe to PATH*), open
*Command Prompt* in the project folder and run `python tools\dashboard_mock_server.py`.

To practise MQTT and Node-RED without a board, run the board simulator ([Node-RED and tools](11-node-red-and-tools.md#112-board-simulator-mqtt)):

```bash
pip install paho-mqtt
python3 tools/mqtt_board_sim.py        # publishes like a real board to test.mosquitto.org
```
