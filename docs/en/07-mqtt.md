# 7. MQTT and Home Assistant

[Docs index](README.md) · [ภาษาไทย](../th/07-mqtt.md)

![MQTT card](../images/web_mqtt.png) ![MQTT on the LCD](../images/lcd_mqtt.png)

The board publishes every sensor value to an MQTT broker and accepts commands back. It works with free public
brokers (Mosquitto, HiveMQ, EMQX), HiveMQ Cloud, and your own EMQX or Mosquitto, in plain TCP or TLS.
The client is Infineon’s MQTT library (coreMQTT + secure-sockets + mbed TLS), MQTT 3.1.1 over TCP.

## 7.1 Connected in one minute

1. The board must be joined to a router with internet access (MQTT does not run in setup-only mode).
2. Web dashboard → **MQTT** card → press **Mosquitto** (or HiveMQ / EMQX (TLS)) → **Save & connect**.
3. Wait for **connected** — on the web, bottom-right of the LCD Home page, and the MQTT switch on the Wi-Fi page.
4. Watch from a PC with the command the card shows, e.g.

   ```bash
   mosquitto_sub -h test.mosquitto.org -t 'cuee/e84-d3e4f5/#' -v
   ```

   or with a GUI client such as MQTTX or MQTT Explorer, using the same host and topic.

`e84-d3e4f5` comes from the last six hex digits of the board’s MAC, so every board in a classroom gets its own topic.
Change it with *client id* / *topic prefix* if you like.

## 7.2 Brokers

| Broker | Host | Port | Security on the card | User / password |
|---|---|---|---|---|
| Mosquitto (public) | `test.mosquitto.org` | 1883 | plain TCP | none |
| | | 8886 | TLS (verify) — Let’s Encrypt | none |
| HiveMQ (public) | `broker.hivemq.com` | 1883 | plain TCP | none |
| EMQX (public) | `broker.emqx.io` | 1883 | plain TCP | none |
| | | 8883 | TLS (verify) — DigiCert Global Root G2 | none |
| HiveMQ Cloud (free tier) | `xxxxxxxx.s1.eu.hivemq.cloud` (cluster page) | 8883 | TLS (verify) | create in the cluster’s Access Management |
| Your own EMQX | your PC’s IP, e.g. `192.168.1.50` | 1883 | plain TCP | as configured |
| | | 8883 | TLS (verify) + upload your own CA, or TLS (no verify) for a quick test | |
| Your own Mosquitto | your PC’s IP | 1883 | plain TCP | as configured |

**Run EMQX with Docker** on a PC in the same network:

```bash
docker run -d --name emqx -p 1883:1883 -p 8883:8883 -p 18083:18083 emqx/emqx:latest
```

Its dashboard is at `http://<pc-ip>:18083` (first login `admin` / `public`, then you must change it). The board
appears under *Clients* once connected. To require a password, enable Authentication there and enter the same
user/password on the MQTT card.

**Mosquitto 2.x** listens on localhost only unless configured. Add to `mosquitto.conf`:

```
listener 1883
allow_anonymous true
```

(or use `password_file` instead of `allow_anonymous true`).

**TLS.** *TLS (verify)* checks the broker certificate against roots built into the firmware — ISRG Root X1/X2
(Let’s Encrypt), DigiCert Global Root CA/G2 and Amazon Root CA 1 — which cover the brokers above. For a broker
with its own CA, enable *Own CA certificate* and paste the CA in PEM form. *TLS (no verify)* encrypts but does not
check who the broker is: for tests only. Since v1.3.0 the board has NTP time, so certificate expiry is checked too
(before the first NTP sync the clock starts at the firmware build time, so valid certificates are not rejected).

## 7.3 Topics

| Topic | Direction | Content |
|---|---|---|
| `<base>/status` | board → | `online` / `offline` (retained; `offline` is the last will) |
| `<base>/info` | board → | Firmware name, version, IP, MAC, dashboard link (retained) |
| `<base>/telemetry` | board → | Every sensor as JSON every N seconds (default 5 s, 1–3600) |
| `<base>/vision` | board → | Detections / top-5 while the camera runs (at most once per second) |
| `<base>/ai` | board → | Edge AI result changed: `{"source","label","score","time"}` |
| `<base>/event` | board → | A rule with the *send MQTT event* action fired: `{"rule","text","time","ts"}` |
| `<base>/cmd/<command>` | → board | Commands (section 7.5) |
| `<base>/reply/<command>` | board → | The command’s result (JSON) |

Telemetry and vision are published with QoS 0; status, info and Home Assistant discovery with QoS 1, retained.

## 7.4 Telemetry JSON

A sensor that does not answer is `null`. `ts`/`time` are `null`/empty until the first NTP sync.
`mb` holds the Modbus points (v1.5.0).

```json
{"uptime_s":812,"ts":1796697130,"time":"2026-12-08T09:32:10+07:00",
 "temp_c":27.46,"humidity_pct":61.2,"pressure_hpa":1008.42,"altitude_m":40.5,
 "accel_ms2":[0.012,-0.034,9.810],"gyro_dps":[0.12,-0.05,0.00],"pitch_deg":0.2,"roll_deg":-0.1,
 "mag_ut":[22.1,-8.3,40.2],"heading_deg":315.0,"heading_cal":1,
 "pots":[4095,2048,0,0],"pots_pct":[100,50,0,0],"sw5":0,"sw6":0,"led":[0,1],
 "cap_btn0":0,"cap_btn1":0,"cap_slider":0,"radar_presence":1,"radar_motion":1234,"radar_energy":2100000,
 "sound_dbfs":-42.3,"sound_peak_dbfs":-20.0,"lcd_page":0,"rgb_mode":2,
 "vision":"running","vision_top":"person","vision_score":88,"vision_objects":1,
 "ai_motion":"wave","ai_motion_score":93,"ai_sound":"?","ai_sound_score":41,"ai_radar":null,"ai_radar_score":null,
 "mb":{"temp":27.3,"humidity":61.2},
 "rssi_dbm":-61,"ip":"192.168.1.57","heap_free":81234}
```

## 7.5 Commanding the board

A command is a [Web API](12-web-api.md) path without `/api/`. The payload is either form (`i=0&on=1`) or flat JSON
(`{"i":0,"on":1}`); an empty payload reads (like GET). The answer arrives on `<base>/reply/<command>`.

```bash
B=cuee/e84-d3e4f5; H=test.mosquitto.org
mosquitto_pub -h $H -t $B/cmd/led     -m '{"i":0,"on":true}'          # LED1 on
mosquitto_pub -h $H -t $B/cmd/led1    -m TOGGLE                       # LED2: ON / OFF / TOGGLE
mosquitto_pub -h $H -t $B/cmd/rgb     -m 'mode=2'                     # RGB matrix as a compass
mosquitto_pub -h $H -t $B/cmd/lcd     -m '{"toast":"Hello MQTT"}'     # message on the LCD (Thai OK)
mosquitto_pub -h $H -t $B/cmd/vision  -m '{"enable":1,"mode":"detect"}'
mosquitto_pub -h $H -t $B/cmd/compass/reset -m 1
mosquitto_pub -h $H -t $B/cmd/state   -n                              # full state → $B/reply/state
```

- Turn remote commands off with *accept commands* on the card (or `MQTT_REMOTE_CMD 0`).
- `wifi/…`, `mqtt/…`, `storage/…`, `settings/…`, `rules`, `time` and `ai/…` (capture, model, unload, threshold)
  are **always refused** over MQTT (403); they can only be changed from the web page on the LAN. Reading `ai`
  (no slash) is allowed.
- Modbus: reading (`modbus`) is allowed; port, points and scans are web-only; `modbus/write` over MQTT works only
  when *allow writes* is ticked on the Modbus card.
- `vision/frame` (raw image) is HTTP-only.

## 7.6 Home Assistant

Tick **Home Assistant** on the card and press *Save & connect*. The board announces itself with MQTT discovery
(Home Assistant must use the same broker in its MQTT integration). You get a device **CUEE E84 xxxxxx** with 20
entities: temperature, humidity, pressure, heading, sound level, radar motion, pots VR1–VR4 (%), Vision result,
AI motion/sound/radar, Wi-Fi signal, presence (radar), LED 1/LED 2 switches, a *Compass calibrate* button and an
RGB-matrix mode selector. Untick it while connected and the board removes all its entities.

## 7.7 Defaults and saved settings

Whatever you *Save & connect* (password and CA included) is saved to flash and used after a restart. The values in
`proj_cm33_ns/app_config.h` are only the starting point (and what *Reset settings* returns to):

```c
#define MQTT_ENABLE             (0)                 /* 1 = connect at boot            */
#define MQTT_HOST               "test.mosquitto.org"
#define MQTT_PORT               (1883U)
#define MQTT_TLS                (0U)                /* 0 plain, 1 TLS verify, 2 TLS no verify */
#define MQTT_USERNAME           ""
#define MQTT_PASSWORD           ""
#define MQTT_CLIENT_ID          ""                  /* empty = from the MAC */
#define MQTT_BASE_TOPIC         ""                  /* empty = cuee/e84-xxxxxx */
#define MQTT_INTERVAL_S         (5U)
#define MQTT_HA_DISCOVERY       (0)
#define MQTT_REMOTE_CMD         (1)
```

> **Security:** a public broker belongs to everyone. Anyone who knows or guesses the topic (`cuee/#` is easy to
> guess) can read your data and send commands (LED, screen, RGB, camera). Use public brokers for learning only.
> For real use, choose HiveMQ Cloud or your own broker with user/password and TLS, or untick *accept commands*.

## 7.8 Going further

- Store telemetry in InfluxDB/Grafana or a database through Node-RED ([Node-RED](11-node-red-and-tools.md)).
- AWS IoT Core needs a client certificate: fill `client_cert` / `private_key` of
  `cy_awsport_ssl_credentials_t` in `proj_cm33_ns/services/mqtt_client.c` (not exposed in the UI yet).
