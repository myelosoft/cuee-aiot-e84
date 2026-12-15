# 7. MQTT และ Home Assistant

[สารบัญ](README.md) · [English](../en/07-mqtt.md)

![การ์ด MQTT](../images/web_mqtt.png) ![MQTT บนจอ](../images/lcd_mqtt.png)

บอร์ดส่งค่าเซนเซอร์ทุกตัวขึ้น MQTT broker และรับคำสั่งกลับได้ ใช้ได้กับ broker ฟรีบนอินเทอร์เน็ต (Mosquitto, HiveMQ, EMQX),
HiveMQ Cloud และ EMQX/Mosquitto ที่ตั้งเอง ทั้งแบบ TCP ธรรมดาและ TLS
client คือไลบรารี MQTT ของ Infineon (coreMQTT + secure-sockets + mbed TLS) รองรับ MQTT 3.1.1 บน TCP

## 7.1 ใช้ได้ใน 1 นาที

1. บอร์ดต้องต่อเราเตอร์ที่ออกอินเทอร์เน็ตได้ (MQTT ไม่ทำงานในโหมด setup ที่มีแต่ SoftAP)
2. เว็บแดชบอร์ด → การ์ด **MQTT** → กด **Mosquitto** (หรือ HiveMQ / EMQX (TLS)) → **Save & connect**
3. รอจนขึ้น **connected** — บนเว็บ, มุมขวาล่างของหน้า Home บนจอ และสวิตช์ MQTT ในหน้า Wi-Fi
4. ดูข้อมูลจาก PC ด้วยคำสั่งที่การ์ดแสดงให้ เช่น

   ```bash
   mosquitto_sub -h test.mosquitto.org -t 'cuee/e84-d3e4f5/#' -v
   ```

   หรือโปรแกรมกราฟิกอย่าง MQTTX, MQTT Explorer โดยใส่ host และ topic เดียวกัน

`e84-d3e4f5` มาจาก 6 หลักท้ายของ MAC ของบอร์ด ทุกบอร์ดในห้องเรียนจึงได้ topic ไม่ซ้ำกัน เปลี่ยนเองได้ที่ *client id* / *topic prefix*

## 7.2 broker ที่ใช้ได้

| broker | host | port | security ในการ์ด | user / password |
|---|---|---|---|---|
| Mosquitto (สาธารณะ) | `test.mosquitto.org` | 1883 | plain TCP | ไม่ต้อง |
| | | 8886 | TLS (verify) — Let’s Encrypt | ไม่ต้อง |
| HiveMQ (สาธารณะ) | `broker.hivemq.com` | 1883 | plain TCP | ไม่ต้อง |
| EMQX (สาธารณะ) | `broker.emqx.io` | 1883 | plain TCP | ไม่ต้อง |
| | | 8883 | TLS (verify) — DigiCert Global Root G2 | ไม่ต้อง |
| HiveMQ Cloud (ฟรี) | `xxxxxxxx.s1.eu.hivemq.cloud` (ดูในหน้า cluster) | 8883 | TLS (verify) | สร้างในเมนู Access Management ของ cluster |
| EMQX ตั้งเอง | IP ของเครื่อง เช่น `192.168.1.50` | 1883 | plain TCP | ตามที่ตั้ง |
| | | 8883 | TLS (verify) + อัปโหลด CA ของตัวเอง หรือ TLS (no verify) ตอนทดลอง | |
| Mosquitto ตั้งเอง | IP ของเครื่อง | 1883 | plain TCP | ตามที่ตั้ง |

**ตั้ง EMQX เองด้วย Docker** บน PC ในวงเดียวกับบอร์ด

```bash
docker run -d --name emqx -p 1883:1883 -p 8883:8883 -p 18083:18083 emqx/emqx:latest
```

หน้า dashboard ของ EMQX อยู่ที่ `http://<ip เครื่อง>:18083` (เข้าครั้งแรกด้วย `admin` / `public` แล้วต้องเปลี่ยนรหัส)
บอร์ดจะปรากฏในหน้า *Clients* เมื่อเชื่อมต่อแล้ว ถ้าต้องการบังคับรหัส ให้เปิด Authentication แล้วใส่ user/password เดียวกันในการ์ด MQTT

**Mosquitto 2.x** ถ้าไม่ตั้งค่าจะรับเฉพาะเครื่องตัวเอง เพิ่มใน `mosquitto.conf`

```
listener 1883
allow_anonymous true
```

(หรือใช้ `password_file` แทน `allow_anonymous true` ถ้าต้องการรหัส)

**TLS** โหมด *TLS (verify)* ตรวจใบรับรองของ broker กับ root ที่ฝังในเฟิร์มแวร์ — ISRG Root X1/X2 (Let’s Encrypt),
DigiCert Global Root CA/G2 และ Amazon Root CA 1 — ซึ่งครอบคลุม broker ในตาราง ถ้า broker ใช้ CA ของตัวเอง ให้เปิด
*Own CA certificate* แล้ววาง CA แบบ PEM · *TLS (no verify)* เข้ารหัสแต่ไม่ตรวจว่าเป็น broker ตัวจริง ใช้ตอนทดลองเท่านั้น
ตั้งแต่ v1.3.0 บอร์ดได้เวลาจาก NTP จึงตรวจวันหมดอายุของใบรับรองด้วย (ก่อนได้เวลา นาฬิกาเริ่มจากเวลาที่ build เฟิร์มแวร์
จึงไม่ปฏิเสธใบรับรองที่ยังใช้ได้)

## 7.3 topic

| topic | ทิศ | เนื้อหา |
|---|---|---|
| `<base>/status` | บอร์ด → | `online` / `offline` (retained; `offline` เป็น last will) |
| `<base>/info` | บอร์ด → | ชื่อเฟิร์มแวร์, เวอร์ชัน, IP, MAC, ลิงก์แดชบอร์ด (retained) |
| `<base>/telemetry` | บอร์ด → | ค่าทุกเซนเซอร์เป็น JSON ทุก N วินาที (ค่าเริ่ม 5 s, 1–3600) |
| `<base>/vision` | บอร์ด → | ผล detection / top-5 ระหว่างเปิดกล้อง (สูงสุด 1 ครั้ง/วินาที) |
| `<base>/ai` | บอร์ด → | ผล Edge AI เปลี่ยน: `{"source","label","score","time"}` |
| `<base>/event` | บอร์ด → | กฎที่มีการกระทำ *send MQTT event* ทำงาน: `{"rule","text","time","ts"}` |
| `<base>/cmd/<คำสั่ง>` | → บอร์ด | คำสั่ง (หัวข้อ 7.5) |
| `<base>/reply/<คำสั่ง>` | บอร์ด → | ผลของคำสั่ง (JSON) |

telemetry และ vision ส่งแบบ QoS 0 ส่วน status, info และ Home Assistant discovery ส่งแบบ QoS 1 retained

## 7.4 JSON ของ telemetry

เซนเซอร์ที่ไม่ตอบเป็น `null` · `ts`/`time` เป็น `null`/ว่างจนกว่าจะได้เวลาจาก NTP · `mb` คือค่าจุด Modbus (v1.5.0)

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

## 7.5 สั่งบอร์ดผ่าน MQTT

คำสั่งคือ path ของ [Web API](12-web-api.md) ที่ตัด `/api/` ออก payload เป็นแบบ form (`i=0&on=1`) หรือ JSON แบบแบน
(`{"i":0,"on":1}`) ก็ได้ payload ว่าง = อ่านค่า (เหมือน GET) คำตอบออกที่ `<base>/reply/<คำสั่ง>`

```bash
B=cuee/e84-d3e4f5; H=test.mosquitto.org
mosquitto_pub -h $H -t $B/cmd/led     -m '{"i":0,"on":true}'          # LED1 ติด
mosquitto_pub -h $H -t $B/cmd/led1    -m TOGGLE                       # LED2: ON / OFF / TOGGLE
mosquitto_pub -h $H -t $B/cmd/rgb     -m 'mode=2'                     # RGB matrix เป็นเข็มทิศ
mosquitto_pub -h $H -t $B/cmd/lcd     -m '{"toast":"สวัสดี MQTT"}'    # ข้อความบนจอ (ไทยได้)
mosquitto_pub -h $H -t $B/cmd/vision  -m '{"enable":1,"mode":"detect"}'
mosquitto_pub -h $H -t $B/cmd/compass/reset -m 1
mosquitto_pub -h $H -t $B/cmd/state   -n                              # สถานะทั้งหมด → $B/reply/state
```

- ปิดการรับคำสั่งได้ด้วยช่อง *accept commands* ในการ์ด (หรือ `MQTT_REMOTE_CMD 0`)
- `wifi/…`, `mqtt/…`, `storage/…`, `settings/…`, `rules`, `time` และ `ai/…` (capture, model, unload, threshold)
  **ถูกปฏิเสธเสมอ** ผ่าน MQTT (ตอบ 403) ตั้งค่าเหล่านี้ได้จากหน้าเว็บในวง LAN เท่านั้น (อ่าน `ai` แบบไม่มี / ได้)
- Modbus: อ่าน (`modbus`) ได้; พอร์ต จุด และ scan ทำได้จากเว็บเท่านั้น; `modbus/write` ผ่าน MQTT ได้เฉพาะเมื่อติ๊ก *allow writes*
- `vision/frame` (ภาพดิบ) ใช้ผ่าน HTTP เท่านั้น

## 7.6 Home Assistant

ติ๊ก **Home Assistant** ในการ์ดแล้วกด *Save & connect* บอร์ดจะประกาศตัวเองผ่าน MQTT discovery (Home Assistant ต้องใช้ broker
ตัวเดียวกันใน MQTT integration) จะได้อุปกรณ์ชื่อ **CUEE E84 xxxxxx** พร้อม 20 entity: อุณหภูมิ, ความชื้น, ความดัน, ทิศ,
ระดับเสียง, การเคลื่อนไหวจากเรดาร์, ลูกบิด VR1–VR4 (%), ผล Vision, ผล AI motion/sound/radar, สัญญาณ Wi-Fi, presence (เรดาร์),
สวิตช์ LED 1/LED 2, ปุ่ม *Compass calibrate* และตัวเลือกโหมด RGB matrix ถ้าเอาติ๊กออกขณะยังเชื่อมต่อ บอร์ดจะลบ entity ทั้งหมดให้

## 7.7 ค่าเริ่มต้นและค่าที่บันทึก

ค่าที่กด *Save & connect* (รวมรหัสผ่านและ CA) ถูกบันทึกลง flash และใช้ต่อหลังรีสตาร์ท ค่าใน `proj_cm33_ns/app_config.h`
เป็นแค่ค่าตั้งต้น (และเป็นค่าที่ *Reset settings* พากลับไป)

```c
#define MQTT_ENABLE             (0)                 /* 1 = ต่อตอนบูต              */
#define MQTT_HOST               "test.mosquitto.org"
#define MQTT_PORT               (1883U)
#define MQTT_TLS                (0U)                /* 0 plain, 1 TLS verify, 2 TLS no verify */
#define MQTT_USERNAME           ""
#define MQTT_PASSWORD           ""
#define MQTT_CLIENT_ID          ""                  /* ว่าง = สร้างจาก MAC */
#define MQTT_BASE_TOPIC         ""                  /* ว่าง = cuee/e84-xxxxxx */
#define MQTT_INTERVAL_S         (5U)
#define MQTT_HA_DISCOVERY       (0)
#define MQTT_REMOTE_CMD         (1)
```

> **ความปลอดภัย:** broker สาธารณะเป็นของทุกคน ใครรู้หรือเดา topic ได้ (`cuee/#` เดาไม่ยาก) ก็อ่านข้อมูลและส่งคำสั่ง
> (LED, จอ, RGB, กล้อง) ได้ ใช้ broker สาธารณะเพื่อเรียนเท่านั้น ใช้งานจริงให้ใช้ HiveMQ Cloud หรือ broker ของตัวเองที่มี
> user/password + TLS หรือเอาติ๊ก *accept commands* ออก

## 7.8 ต่อยอด

- เก็บ telemetry ลง InfluxDB/Grafana หรือฐานข้อมูลผ่าน Node-RED ([Node-RED](11-node-red-and-tools.md))
- AWS IoT Core ต้องใช้ client certificate: ใส่ `client_cert` / `private_key` ของ `cy_awsport_ssl_credentials_t`
  ใน `proj_cm33_ns/services/mqtt_client.c` (ยังไม่มีในหน้าเว็บ)
