# 12. Web API reference

[Docs index](README.md) · [ภาษาไทย](../th/12-web-api.md)

Every button on the dashboard is one HTTP call, so anything you can click you can script. Parameters are accepted in
the query string or as an `application/x-www-form-urlencoded` body. Replies are JSON unless noted.

## 12.1 Endpoints

| Method | Path | Parameters | Result |
|---|---|---|---|
| GET | `/` | — | The dashboard (gzip) |
| GET | `/api/state` | — | Every sensor + network status |
| GET | `/api/info` | — | Firmware name and version |
| POST | `/api/led` | `i=0\|1` and `on=0\|1`, or `toggle=1` | SoM LEDs |
| POST | `/api/rgb` | `mode=0..4` \| `fill=0..7` \| `clear=1` \| `x=&y=&c=` | RGB matrix |
| POST | `/api/lcd` | `page=0..5` \| `toast=<text>` | Change LCD page / show a message |
| POST | `/api/compass/reset` | — | Restart compass calibration |
| POST | `/api/wifi/scan` | — | Start a scan |
| GET | `/api/wifi/list` | — | Last scan result |
| POST | `/api/wifi/join` | `ssid=&pass=` | Join a router |
| POST | `/api/wifi/ap` | `on=0\|1` | Setup network on/off |
| POST | `/api/wifi/forget` | — | Delete the saved Wi-Fi |
| GET | `/api/vision` | — | Camera/NPU state, timings, boxes (in 320×240 image coordinates) or top-5 |
| POST | `/api/vision` | `enable=0\|1`, `mode=classify\|detect`, `conf=5..95`, `opts=0..15` | Start/stop, mode, threshold, image options (bits: 1 Bytes, 2 R⇄B, 4 Mirror, 8 Flip) |
| GET | `/api/vision/frame` | — | Latest 160×120 RGB565 little-endian image (38 400 raw bytes) |
| GET | `/api/mqtt` | — | MQTT settings (password never returned), state, message counts, effective client id / topic |
| POST | `/api/mqtt` | `enable= host= port= tls=0\|1\|2 user= pass= id= base= interval= ha= cmd=` | Change settings and reconnect (send only what changes) |
| POST | `/api/mqtt/ca` | body = PEM (`text/plain`), or `?clear=1` | CA for your own broker |
| GET / POST | `/api/modbus` | `en= baud= parity=N\|E\|O stop= tmo= mqttw=` | Modbus state / port settings ([Modbus](08-modbus.md)) |
| GET / POST | `/api/modbus/points` | body = one point per line | Point list |
| POST | `/api/modbus/request` | `slave= fc= addr= count=` | One request |
| POST | `/api/modbus/write` | `slave= addr= value=` or `fc=16 values=` | Write |
| POST | `/api/modbus/scan` | `from= to= fc= addr=` | Scan |
| GET | `/api/ai` | — | Edge AI models, labels, probabilities, compute time ([Edge AI](06-edge-ai.md)) |
| POST | `/api/ai/capture` | `src=motion\|sound\|radar` | One fresh raw window (binary) |
| POST | `/api/ai/model` | `src=` + body = `.cai` (≤ 128 KB) | Load + save a model |
| POST | `/api/ai/unload` | `src=` | Remove a model |
| POST | `/api/ai/threshold` | `src=&thr=0..100` | Minimum confidence |
| GET | `/api/rules` | — | All rules + live state + variables with current values ([Rules](09-rules.md)) |
| POST | `/api/rules` | body = one rule per line (`text/plain`) | Replace all rules (error names the line; old rules kept) |
| GET / POST | `/api/time` | `server=` `tz=` (minutes, −720..840) | Time, zone, NTP state |
| GET | `/api/storage` | — | Volume state, space, write count, saved files |
| POST | `/api/settings/reset` | `confirm=yes` | Delete every saved setting |
| POST | `/api/storage/format` | `confirm=yes` | Wipe the whole volume |

## 12.2 Examples

```bash
B=http://192.168.1.57
curl $B/api/state
curl -X POST "$B/api/rgb?mode=2"                         # RGB matrix as a compass
curl -X POST $B/api/lcd --data-urlencode "toast=สวัสดี"   # Thai message on the LCD
curl -X POST $B/api/vision -d enable=1 -d mode=detect     # start detection
curl $B/api/vision                                        # read results
```

Python:

```python
import requests
B = "http://192.168.1.57"
s = requests.get(f"{B}/api/state", timeout=5).json()
print(s["temp_c"], s["humidity_pct"])
requests.post(f"{B}/api/led", data={"i": 0, "on": 1}, timeout=5)
```

## 12.3 Who may call what

| Caller | Allowed |
|---|---|
| Web page / HTTP on the LAN | Everything |
| MQTT `<base>/cmd/…` | Everything except `wifi/*`, `mqtt/*`, `storage/*`, `settings/*`, `rules`, `time`, `ai/*`, Modbus configuration; `modbus/write` only with *allow writes* |
| Automation rules | The actions listed in [Rules](09-rules.md); never Wi-Fi, MQTT, time or rules |

There is no authentication on HTTP; keep the board on a trusted network. See [SECURITY.md](../../SECURITY.md).
