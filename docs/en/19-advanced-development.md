# 19. Advanced development: forking and extending

[Docs index](README.md) · [ภาษาไทย](../th/19-advanced-development.md)

For experienced embedded developers who want to take this repository further on their own: a research platform, a
product prototype, a port to another board, or one of the roadmap items. Read the
[Developer guide](13-developer-guide.md) and [Architecture](03-architecture.md) first; this guide adds what you need to
know to change the design safely.

## 19.1 Start a fork the right way

```bash
git clone https://github.com/<you>/cuee-aiot-e84.git
cd cuee-aiot-e84
git remote add upstream https://github.com/myelosoft/cuee-aiot-e84.git
git fetch upstream && git merge upstream/main      # later, to pick up fixes
```

- **Stay merge-friendly.** Prefer new files to edits of existing ones, and put optional behaviour behind a build
  switch in the same style as the existing `CUEE_*` options (`VAR ?= default` and `DEFINES += VAR=$(VAR)` in the
  project Makefile; see `proj_cm55/Makefile`).
- **Keep CI on.** `.github/workflows/host-tests.yml` runs `tools/check_repo.py` and the host tests on every push to
  your fork as well.
- **Pin your toolchain.** ModusToolbox 3.6 and the library tags in `proj_*/deps/*.mtb` are what the board results
  were measured with. Record any change in your changelog.

## 19.2 Give your fork its own identity

So that users, brokers and Home Assistant never confuse your boards with this project’s:

| What | Where |
|---|---|
| Firmware name and version | `APP_FW_NAME`, `APP_FW_VERSION` in `shared/include/app_shared.h` |
| LCD title bar (“by NKR ESID CUEE”) | `proj_cm55/app/ui.c` |
| Web page title, header and footer | `proj_cm33_ns/web/dashboard.html`, then `python3 tools/embed_web.py` |
| Setup network name and password | `WIFI_AP_SSID_PREFIX`, `WIFI_AP_PASSWORD` in `proj_cm33_ns/app_config.h` |
| MQTT client ID and base topic (`cuee/e84-…`) | `proj_cm33_ns/services/mqtt_client.c`, defaults in `app_config.h`; Node-RED flows (`BASE` in `tools/node-red/gen_flows.py`); simulator `--base` |
| Home Assistant unique IDs (prefix `cuee`) | `mqtt_client.c` — changing it creates new entities in existing installations |
| Settings folder `/cuee/` on flash | `proj_cm33_ns/services/settings.c` — changing it hides settings saved by earlier firmware |
| README, `CITATION.cff`, `NOTICE` | Add your own copyright line to `NOTICE` and keep the existing ones |

Apache-2.0 §6 does not grant use of names: describe your fork as “based on AIoT PSoC Edge E84 by NKR ESID CUEE”, and
do not present it as made or endorsed by the authors, the ESID laboratory or Chulalongkorn University. Mark the files
you change (§4(b)) and keep `LICENSE` and `NOTICE` (§4(a), §4(d)).

## 19.3 Invariants you must keep

These are the decisions the rest of the code relies on. Break one and the failure is usually intermittent.

1. **One writer per shared block.** Every block in `app_shared_t` has one writer core and one writer task, published
   with `shm_publish()` (sequence lock) and read with `shm_read()`, which can return `false` — keep the previous copy
   then. Two writers on one block will corrupt it without any error.
2. **Commands are single-producer rings.** CM33 → CM55 goes through `cmd_to_cm55()` (serialised by a mutex), and the
   CM55 executes it in the `switch` in `proj_cm55/app/app_core.c`. To add one, add an ID to `app_cmd_id_t` (below 32
   for the CM33, 32 and up for the CM55) and a `case`. Adding an ID does not change the layout; changing any structure
   does, so bump `APP_SHARED_VERSION` and flash both cores together.
3. **The shared window is fixed.** 256 KB of SOCMEM at `0x262FC000`, non-cacheable on the CM55: the AI exchange buffer
   (first 128 KB), the vision preview (from +128 KB) and the `app_shared_t` block (last 32 KB, with a compile-time size
   check against `APP_SHARED_MAX_SIZE`). Big data goes in its own area, not in `app_shared_t`.
4. **One owner per bus** ([Architecture 3.3](03-architecture.md#33-bus-ownership)). SCB5 is used only from the CM55 GFX
   task; a second task on it will eventually hang the I2C bus.
5. **Flash writes park the CM55.** The CM55 runs code from the same QSPI flash the CM33 erases. Every write goes through
   `storage_*`/`settings_*` and the XIP guard; code that runs while parked must live in ITCM (see
   `proj_cm55/app/xip_guard_cm55.c`), and the guard refuses while the NPU is reading weights
   ([Storage and time 10.2](10-storage-and-time.md#102-how-it-works--the-xip-guard)).
6. **Shared pins have one owner at a time.** P17.5/P17.7 are buttons, camera control and RS-485 direction; the camera
   data pins overlap CAN and mikroBUS ([Hardware 2.4](02-hardware.md#24-shared-pins--read-this-before-wiring-anything)).
   Pin ownership lives in `proj_cm33_ns/drivers/board_io.c`.
7. **Every API path is reachable from three places** — HTTP, MQTT `<base>/cmd/...` and rule actions. Anything that
   changes configuration must be in `local_only` in `api.c` ([Web API 12.3](12-web-api.md#123-who-may-call-what)).

## 19.4 Memory and timing budgets

From the BSP memory map (`bsps/TARGET_KIT_PSE84_AI/config/GeneratedSource/cymem_*.h`):

| Region | Size | Notes |
|---|---|---|
| CM33 NS image in QSPI (`m33_nvm`) | 2 MB | |
| CM33 NS SRAM (`m33_code` + `m33_data`) | 404 KB + 252 KB | FreeRTOS heap 90 KB (`proj_cm33_ns/FreeRTOSConfig.h`) |
| CM55 image in QSPI (`m55_nvm`), executed in place | 6 MB | Both YOLO models take about 5.3 MB of it |
| CM55 ITCM / DTCM (`m55_code` / `m55_data`) | 256 KB / 256 KB | Park loop and hot code in ITCM |
| CM55 SOCMEM (`m55_data_secondary`) | 2.7 MB | Tensor arena, camera buffers; FreeRTOS heap 128 KB |
| Graphics memory (`gfx_mem`) | 1.8 MB | LVGL frame buffers |
| Shared window (`m33_m55_shared`) | 256 KB | See invariant 3 |
| LittleFS volume in QSPI | 0x00C00000–0x04000000 | 208 blocks × 256 KB |

- Check sizes after every change: the `.map` files under each `proj_*/build/` folder, or `arm-none-eabi-size` on the
  ELF files. The `[HB]` console line reports free heap at run time.
- Both cores use FreeRTOS stack-overflow checking (mode 2); an overflow prints `FATAL: stack overflow in task '…'` and
  halts. A failed `malloc` prints `WARN: malloc failed` and the caller handles `NULL`.
- Task periods and priorities are listed in [Architecture 3.5](03-architecture.md#35-main-tasks). For profiling, the
  DWT cycle counter is available (the XIP guard already uses it).

## 19.5 Debugging

- **Serial console first.** Every subsystem prints tagged lines (`[SENS]`, `[NET]`, `[FS]`, `[MB]`, `[HB]` …) at
  115200 baud. Most field problems are visible there before you attach a debugger.
- **Addresses to lines.** Keep the ELF files of every build you flash (`make_release.sh` copies them to `elf/`) and use
  `arm-none-eabi-addr2line -e proj_cm55.elf 0x…`.
- **On-chip debugging** goes through KitProg3. ModusToolbox can generate IDE launch configurations for the application
  (its standard `make vscode` / `make eclipse` targets); attach to the CM33 or the CM55 as needed. After a debugger
  reset the LCD backlight stays dark — that is the known cold-start requirement, not your bug.
- **`CONFIG=Debug`** builds with `-Og` and turns `configASSERT` into a halt. If the CM55 image no longer fits, combine it
  with `VISION_MODELS=det`.
- **Logic first, hardware second.** The host suite compiles the CM33 services and the CM55 AI engine with
  AddressSanitizer and UBSan; reproduce a logic bug there with a new mock in `tests/host/mock/` before chasing it on
  the board.

## 19.6 Libraries, patches and toolchain upgrades

- **Library versions** live in `proj_*/deps/*.mtb` (`URL#tag#path`). Change a tag or add a file, then run
  `bash tools/setup.sh` (it runs `make getlibs` for all three projects and re-applies the patches).
- **Patches** in `patches/<library>/` are unified diffs against `mtb_shared/`, with a header that says why the patch
  exists ([Developer guide 13.11](13-developer-guide.md#1311-library-patches)). When a library is upgraded, check whether
  each patch is still needed before you drop it; the I3C macro bug in
  [docs/upstream](../upstream/infineon-i3c-err-event.md) is still present in `mtb-dsl-pse8xxgp` release-v1.9.0.
- **ModusToolbox upgrades:** `CUEE_MTB_VERSION=x.y` selects another tools version. GCC 14 already rejects implicit
  declarations; newer compilers may add warnings that the build treats as problems.
- **LVGL upgrades:** review `proj_cm55/lv_conf.h` against the new template and the `CY_IGNORE` list in
  `proj_cm55/Makefile`.

## 19.7 Porting to another board

| Portable (tested on a PC today) | Board-specific |
|---|---|
| `proj_cm33_ns/services/` (API, rules, settings, MQTT logic, Modbus protocol, time) | `bsps/` (pins, clocks, memory map, linker scripts) |
| The web page and AI Studio (`proj_cm33_ns/web/`) | `proj_cm33_ns/drivers/` (sensors, pin ownership, RS-485) |
| The Edge AI engine (`proj_cm55/ai/`) | `proj_cm55/display/`, `io/`, `radar/`, `audio/`, `vision/camera/` |
| Vision pre/post-processing (`vision_pre.c`, `vision_post.c`) | LittleFS geometry, XIP guard addresses, shared-window address |

For another PSoC Edge kit, start from Infineon’s BSP for that kit, keep or adapt the memory-region names used above,
move `APP_SHARED_ADDR`, `AI_XBUF_ADDR` and `VIS_PREVIEW_ADDR` if the shared window moves, and rewrite the pin map in
`board_io.c`. The host tests tell you quickly whether the portable half still behaves.

## 19.8 Starting points for the roadmap

These are directions, not finished designs; open an issue to compare notes before you start.

- **Bluetooth LE.** The kit’s radio is a combined Wi-Fi and Bluetooth chip, and the BSP already defines the
  `CYBSP_BT_*` pins. You will need Infineon’s Bluetooth stack libraries, a home core (the CM33, next to networking),
  RAM for the stack, and Wi-Fi coexistence testing. A Web Bluetooth dashboard can reuse the JSON from `api_state()`.
- **Firmware update (OTA).** The memory map already has image trailers for each core and `configs/` combines the
  images at build time. An OTA design must download into a secondary slot through the XIP guard, verify a signature,
  and only then let the boot chain switch — follow Infineon’s PSoC Edge boot and update documentation.
- **OPTIGA Trust M on mikroBUS.** Check which bus the mikroBUS I2C lines use and which core owns it, and note that the
  camera data pins overlap mikroBUS ([Vision 5.5](05-vision.md#55-camera-pins-and-switches)). Use it for TLS keys
  through mbed TLS.
- **USB HID.** Device mode (the board as a keyboard) and host mode (reading a barcode scanner) need different USB stacks;
  decide which core owns USB before you start.
- **External I2C sensors (e.g. BME280).** The 3.3 V header I2C (SCB5) belongs to the CM55 GFX task: add the driver in
  `proj_cm55/io/` and poll it from that task, or move the bus ownership deliberately and document it.

## 19.9 From prototype to product

This firmware is built for teaching and labs. Before devices leave a lab:

- [ ] Add authentication and HTTPS to the web server, or turn it off in the field.
- [ ] Protect stored credentials (encrypt them or keep keys in a secure element) and give every device its own setup
      password instead of `cuee1234`.
- [ ] Use TLS with certificate verification and per-device MQTT credentials; turn off *accept commands* if unused.
- [ ] Add a hardware watchdog — the firmware does not enable one yet. A supervisor task can watch
      `cm33_heartbeat`/`cm55_heartbeat` in the shared block.
- [ ] Provision secure boot and lock the debug port.
- [ ] Replace the AGPL-3.0 YOLO models (or license them) and settle the Infineon terms for distributing images
      ([Binary releases](../CREDITS.md#binary-releases)).
- [ ] Design OTA with rollback before the first unit ships.
- [ ] Run the board checklist in [Testing and status 14.4](14-testing-and-status.md#144-what-to-check-on-a-board-next)
      and a multi-day soak test.

## 19.10 Giving back

Small, focused fixes are welcome as pull requests here; fixes to Infineon or TESAIoT code belong upstream
([docs/upstream](../upstream/README.md)). If you publish a fork, open an issue with a link so other schools can find it.
