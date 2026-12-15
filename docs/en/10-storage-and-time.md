# 10. Storage and time

[Docs index](README.md) · [ภาษาไทย](../th/10-storage-and-time.md)

## 10.1 What is saved to flash

Files live in `/cuee/` on a LittleFS volume in the external QSPI flash.

| File | Saved when |
|---|---|
| `wifi.cfg` | A join succeeds after *Join* (web or screen). The next boot uses it instead of `app_config.h` |
| `mqtt.cfg`, `mqtt_ca.cfg` | *Save & connect* / CA upload on the MQTT card (password and CA included) |
| `time.cfg` | *Save* on the Time & storage card (NTP server, time zone) |
| `rules.cfg` | A rule is added, edited, deleted, enabled or disabled |
| `modbus.cfg`, `mbpts.cfg` | Modbus port settings and point list change |
| `ai_motion.cai`, `ai_sound.cai`, `ai_radar.cai` | *Deploy* in AI Studio (one model per source) |
| `ai_thr_<n>.cfg` | The AI confidence threshold of a source changes |

Buttons on the **Time & storage** card: *Reset settings* deletes everything above (the board returns to the values
in `app_config.h` after a restart), *Format flash* wipes the whole volume. The Wi-Fi card’s *Forget saved* deletes
only the Wi-Fi file. The card also shows the volume state, free space, number of writes and the saved files.

## 10.2 How it works — the XIP guard

Both the CM33 and the CM55 execute code straight from the same QSPI flash that holds the files
(execute-in-place, XIP). While the flash is being erased or written it cannot be read, so a CM55 running from
flash would crash. The solution (the “XIP guard”, the same idea as TESAIoT’s):

1. The CM33 asks the CM55 to **park** through shared memory. The CM55 disables interrupts and spins in a function
   placed in **ITCM** (RAM inside the core).
2. The CM33 erases/writes the flash with code that runs from RAM (the SMIF driver and serial-memory are placed in
   RAM by the linker script).
3. The CM33 releases the CM55.

What this firmware adds:

- The CM55 **refuses to park while the NPU is busy** — the Ethos-U55 reads model weights from flash by itself, and
  stopping the CPU does not stop the NPU. The write waits for the current frame to finish.
- Rapid changes are **batched for 0.5 s** and written once.
- Writes are **atomic** (temporary file, then rename) and retried on failure.
- During a block erase the LCD may freeze for under a second; this is rare because files are only written when
  something changes.

The volume sits at QSPI offset `0x00C00000–0x04000000` (208 blocks × 256 KB), the same place and format as the
TESAIoT SDK, so neither firmware overwrites the other’s code and you can switch between them with the files intact.

**Do not** use the flash for high-rate logging (e.g. a value every second): send data out over MQTT or Node-RED.

### Using it from your own code

```c
bool ok = storage_write("/cuee/myfile", buf, len);  /* atomic, goes through the XIP guard */
int  n  = storage_read("/cuee/myfile", buf, cap);   /* -1 = missing */
settings_put("mykey", text, strlen(text));          /* /cuee/mykey.cfg, batched for values that change often */
settings_get("mykey", buf, cap);
```

Call these from a low-priority task — erasing a block takes time.

## 10.3 The clock (NTP)

Once the board is online it asks an NTP server (default `pool.ntp.org`) for the time every hour, sets the RTC in
UTC and displays local time in the chosen zone (default UTC+07:00). Time is used in telemetry (`ts`, `time`), MQTT
events, rules that use hour/minute/weekday, the web page header and TLS certificate-expiry checks.

Before the first sync the clock starts at the firmware build time, so time-based rules do not fire yet.

- Web: **Time & storage** card → NTP server and time zone → *Save*.
- API: `GET /api/time`, `POST /api/time` with `server=` and `tz=` (minutes east of UTC, −720…840; Thailand 420).
- Defaults: `TIME_NTP_SERVER` and `TIME_TZ_MIN` in `app_config.h`.
- If your network blocks UDP port 123, use a LAN NTP server or try `time.google.com` / `th.pool.ntp.org`.
- This is plain SNTP (no authenticated time).
