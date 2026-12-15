#!/usr/bin/env python3
# Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
# SPDX-License-Identifier: Apache-2.0
"""Pretend to be an AIoT PSoC Edge E84 board on MQTT (no hardware needed).

Publishes the same topics and JSON as the firmware, and answers commands the
same way, so you can build Node-RED flows, Home Assistant dashboards or your
own app before the board is on the network.

    pip install paho-mqtt
    python3 tools/mqtt_board_sim.py                         # test.mosquitto.org
    python3 tools/mqtt_board_sim.py --host 192.168.1.50 --id e84-lab01
    python3 tools/mqtt_board_sim.py --host xxx.s1.eu.hivemq.cloud --port 8883 --tls \
                                    --user me --password secret

Topics (base = cuee/<id>):
    <base>/status       "online" / "offline" (retained, last will)
    <base>/info         firmware info (retained)
    <base>/telemetry    every --interval seconds
    <base>/event        a rule fired (simulated: someone walks in)
    <base>/ai           an on-board AI result changed (simulated)
    <base>/cmd/<name>   commands in: led, lcd, rgb, vision, compass/reset, state
    <base>/reply/<name> the answer to each command
"""
import argparse
import datetime
import json
import math
import random
import ssl
import sys
import time
import urllib.parse

try:
    import paho.mqtt.client as mqtt
except ImportError:
    sys.exit("pip install paho-mqtt")

VISION_LABELS = ["person", "cup", "laptop", "cell phone", "chair", "bottle"]
LOCAL_ONLY = ("wifi", "mqtt", "storage", "settings", "rules", "time")


class Board:
    def __init__(self, args):
        self.a = args
        self.base = args.base or ("cuee/" + args.id)
        self.t0 = time.time()
        self.led = [0, 0]
        self.rgb_mode = 0
        self.lcd_page = 0
        self.vision_on = True
        self.vision_mode = "classify"
        self.presence = 0
        self.tz = datetime.timezone(datetime.timedelta(minutes=args.tz))

    # ---- telemetry, same keys as api_telemetry() in the firmware --------------
    def telemetry(self):
        t = time.time() - self.t0
        # someone walks in for ~40 s every 2 minutes
        was = self.presence
        self.presence = 1 if (t % 120) < 40 else 0
        heading = (t * 3) % 360
        vis_top, vis_score = "", 0
        if self.vision_on:
            if self.presence:
                vis_top, vis_score = "person", random.randint(70, 96)
            else:
                vis_top, vis_score = random.choice(VISION_LABELS[1:]), random.randint(35, 80)
        now = datetime.datetime.now(self.tz)
        d = {
            "ts": int(time.time()),
            "time": now.strftime("%Y-%m-%dT%H:%M:%S") + now.strftime("%z")[:3] + ":" + now.strftime("%z")[3:],
            "uptime_s": int(t),
            "temp_c": round(28 + 3 * math.sin(t / 300) + random.uniform(-0.1, 0.1), 2),
            "humidity_pct": round(62 + 8 * math.sin(t / 420), 1),
            "pressure_hpa": round(1009.5 + random.uniform(-0.2, 0.2), 2),
            "altitude_m": 31.9,
            "heading_deg": round(heading, 1), "heading_cal": 3,
            "pitch_deg": round(5 * math.sin(t / 7), 1), "roll_deg": round(3 * math.cos(t / 9), 1),
            "accel_ms2": [0.1, 0.2, 9.79], "gyro_dps": [0.0, 0.1, -0.1],
            "mag_ut": [round(30 * math.cos(math.radians(heading)), 1),
                       round(30 * math.sin(math.radians(heading)), 1), -38.2],
            "pots": [1024, 2048, 3072, 4095], "pots_pct": [25, 50, 75, 100],
            "sw5": 0, "sw6": 0, "led": list(self.led), "rgb_mode": self.rgb_mode, "lcd_page": self.lcd_page,
            "cap_btn0": 0, "cap_btn1": 0, "cap_slider": 0,
            "radar_presence": self.presence, "radar_motion": random.randint(20, 90) if self.presence else 0,
            "radar_energy": random.randint(100, 900) if self.presence else 12,
            "sound_dbfs": round(random.uniform(-62, -48) + (12 if self.presence else 0), 1),
            "sound_peak_dbfs": -30.0,
            "vision": self.vision_mode if self.vision_on else "off",
            "vision_top": vis_top, "vision_score": vis_score,
            "vision_objects": (1 if vis_top == "person" else 0) if self.vision_mode == "detect" else 0,
            # on-board AI (AI Studio models): label or "?" below the threshold, null = no model
            "ai_motion": "wave" if (t % 30) < 8 else "idle", "ai_motion_score": random.randint(80, 99),
            "ai_sound": "clap" if self.presence and random.random() < 0.2 else "quiet",
            "ai_sound_score": random.randint(70, 99),
            "ai_radar": None, "ai_radar_score": None,
            # Modbus points (an XY-MD02 on RS-485)
            "mb": {"temp": round(26.5 + math.sin(t / 200), 1), "humidity": round(58 + 4 * math.sin(t / 300), 1)},
        }
        return d, (self.presence and not was)

    # ---- commands, same rules as handle_command() / api_call() ----------------
    def command(self, name, payload):
        p = payload.decode("utf-8", "replace").strip()
        if p.startswith("{"):
            try:
                form = {k: str(v) for k, v in json.loads(p).items()}
            except ValueError:
                return {"ok": False, "error": "payload: a=1&b=2 or a flat JSON object"}
        else:
            form = dict(urllib.parse.parse_qsl(p, keep_blank_values=True))
        if name.split("/")[0] in LOCAL_ONLY:
            return {"ok": False, "error": "settings only from the web page"}
        if name in ("led0", "led1"):
            w = p.lower()
            i = int(name[3])
            if w in ("on", "1", "true"):
                self.led[i] = 1
            elif w in ("off", "0", "false"):
                self.led[i] = 0
            elif w == "toggle":
                self.led[i] ^= 1
            else:
                return {"ok": False, "error": "payload ON, OFF or TOGGLE"}
            return {"ok": True}
        if name == "led":
            i = int(form.get("i", "0"))
            if i not in (0, 1):
                return {"ok": False, "error": "i must be 0 or 1"}
            if "toggle" in form:
                self.led[i] ^= 1
            else:
                self.led[i] = 1 if form.get("on", "0") in ("1", "true") else 0
            return {"ok": True}
        if name == "lcd":
            if "toast" in form:
                print("  LCD toast: %s" % form["toast"])
            if "page" in form:
                self.lcd_page = max(0, min(5, int(form["page"])))
            return {"ok": True}
        if name == "rgb":
            if "mode" in form:
                self.rgb_mode = max(0, min(4, int(form["mode"])))
            return {"ok": True}
        if name == "vision":
            if "enable" in form:
                self.vision_on = form["enable"] in ("1", "true")
            if form.get("mode") in ("classify", "detect"):
                self.vision_mode = form["mode"]
            return {"enabled": self.vision_on, "mode": self.vision_mode}
        if name == "compass/reset":
            print("  compass calibration restarted")
            return {"ok": True}
        if name == "state":
            return self.telemetry()[0]
        return {"ok": False, "error": "unknown endpoint"}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--host", default="test.mosquitto.org")
    ap.add_argument("--port", type=int, default=None)
    ap.add_argument("--tls", action="store_true", help="TLS, verify with the system CA store")
    ap.add_argument("--insecure", action="store_true", help="TLS without verifying (self-signed test brokers)")
    ap.add_argument("--user", default="")
    ap.add_argument("--password", default="")
    ap.add_argument("--id", default="e84-sim01", help="client id part; topics are cuee/<id>/...")
    ap.add_argument("--base", default="", help="full base topic (overrides cuee/<id>)")
    ap.add_argument("--interval", type=float, default=5.0)
    ap.add_argument("--tz", type=int, default=420, help="minutes east of UTC (Thailand 420)")
    ap.add_argument("--count", type=int, default=0, help="stop after N telemetry messages (0 = forever)")
    a = ap.parse_args()
    port = a.port or (8883 if (a.tls or a.insecure) else 1883)
    b = Board(a)

    try:
        c = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="cuee-" + a.id)
    except AttributeError:                       # paho-mqtt 1.x
        c = mqtt.Client(client_id="cuee-" + a.id)
    if a.user:
        c.username_pw_set(a.user, a.password)
    if a.tls or a.insecure:
        ctx = ssl.create_default_context()
        if a.insecure:
            ctx.check_hostname = False
            ctx.verify_mode = ssl.CERT_NONE
        c.tls_set_context(ctx)
    c.will_set(b.base + "/status", "offline", qos=1, retain=True)

    def on_connect(cl, ud, flags, rc, props=None):
        print("connected to %s:%d as %s (rc=%s)" % (a.host, port, b.base, rc))
        cl.publish(b.base + "/status", "online", qos=1, retain=True)
        cl.publish(b.base + "/info", json.dumps({
            "name": "AIoT PSoC Edge E84 by NKR ESID CUEE (simulator)", "version": "sim",
            "board": "TESAIoT Dev Kit (KIT_PSE84_AI)", "client_id": "cuee-" + a.id, "ip": "127.0.0.1",
            "mac": "00:00:00:00:00:00", "dashboard": "", "telemetry_s": a.interval, "commands": True}),
            qos=1, retain=True)
        cl.subscribe(b.base + "/cmd/#")

    def on_message(cl, ud, m):
        name = m.topic[len(b.base) + 5:]
        reply = b.command(name, m.payload)
        print("cmd %-14s %-40s -> %s" % (name, m.payload[:40].decode("utf-8", "replace"), reply.get("ok", True)))
        cl.publish(b.base + "/reply/" + name, json.dumps(reply, ensure_ascii=False))

    c.on_connect = on_connect
    c.on_message = on_message
    c.connect(a.host, port, 60)
    c.loop_start()
    for _ in range(100):                         # wait for CONNACK + subscribe
        if c.is_connected():
            break
        time.sleep(0.1)
    time.sleep(0.5)
    n = 0
    last_ai = {}
    try:
        while a.count == 0 or n < a.count:
            d, walked_in = b.telemetry()
            c.publish(b.base + "/telemetry", json.dumps(d, ensure_ascii=False))
            for src in ("motion", "sound"):
                lab = d["ai_" + src]
                if lab != last_ai.get(src):
                    last_ai[src] = lab
                    c.publish(b.base + "/ai", json.dumps({"source": src, "label": lab, "score": d["ai_" + src + "_score"],
                                                          "time": d["time"]}))
            if walked_in:
                c.publish(b.base + "/event", json.dumps({
                    "rule": "someone in", "text": "presence at %.1f C" % d["temp_c"],
                    "time": d["time"], "ts": d["ts"]}, ensure_ascii=False))
            n += 1
            time.sleep(a.interval)
    except KeyboardInterrupt:
        pass
    c.publish(b.base + "/status", "offline", qos=1, retain=True).wait_for_publish(3)
    c.loop_stop()
    c.disconnect()


if __name__ == "__main__":
    main()
