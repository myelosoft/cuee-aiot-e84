#!/usr/bin/env python3
# Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
# SPDX-License-Identifier: Apache-2.0
"""Generate the Node-RED flow pack for AIoT PSoC Edge E84 by NKR ESID CUEE.

    python3 tools/node-red/gen_flows.py      # rewrites the two .json files

cuee-e84-basic.json      core nodes only (works on any Node-RED >= 3)
cuee-e84-dashboard.json  needs @flowfuse/node-red-dashboard (Dashboard 2.0)

Both subscribe to cuee/+/... so they pick up any board that uses the default
base topic. If you changed the base topic on the board, change "cuee/+" in the
MQTT-in nodes (or set BASE below and run this script again).
"""
import json
import os
import itertools

BASE = "cuee/+"
BROKER = "test.mosquitto.org"
PORT = 1883
HERE = os.path.dirname(os.path.abspath(__file__))

_ids = itertools.count(1)


def nid(prefix):
    return "%s%04d" % (prefix, next(_ids))


# --------------------------------------------------------------------------- #
# shared pieces
# --------------------------------------------------------------------------- #
def broker_node(bid):
    return {
        "id": bid, "type": "mqtt-broker", "name": "MQTT broker (edit me)",
        "broker": BROKER, "port": str(PORT), "clientid": "", "autoConnect": True,
        "usetls": False, "protocolVersion": "4", "keepalive": "60",
        "cleansession": True, "autoUnsubscribe": True,
        "birthTopic": "", "birthQos": "0", "birthRetain": "false", "birthPayload": "", "birthMsg": {},
        "closeTopic": "", "closeQos": "0", "closeRetain": "false", "closePayload": "", "closeMsg": {},
        "willTopic": "", "willQos": "0", "willRetain": "false", "willPayload": "", "willMsg": {},
        "userProps": "", "sessionExpiry": "",
    }


def tab(tid, label, info):
    return {"id": tid, "type": "tab", "label": label, "disabled": False, "info": info, "env": []}


def comment(z, x, y, name, info=""):
    return {"id": nid("c"), "type": "comment", "z": z, "name": name, "info": info, "x": x, "y": y, "wires": []}


def mqtt_in(z, x, y, topic, broker, name, datatype="auto-detect", wires=None):
    return {"id": nid("i"), "type": "mqtt in", "z": z, "name": name, "topic": topic, "qos": "0",
            "datatype": datatype, "broker": broker, "nl": False, "rap": True, "rh": 0, "inputs": 0,
            "x": x, "y": y, "wires": [wires or []]}


def mqtt_out(z, x, y, broker, name="to the board"):
    return {"id": nid("o"), "type": "mqtt out", "z": z, "name": name, "topic": "", "qos": "0",
            "retain": "false", "respTopic": "", "contentType": "", "userProps": "", "correl": "",
            "expiry": "", "broker": broker, "x": x, "y": y, "wires": []}


def func(z, x, y, name, code, outputs=1, wires=None, init=""):
    return {"id": nid("f"), "type": "function", "z": z, "name": name, "func": code, "outputs": outputs,
            "timeout": 0, "noerr": 0, "initialize": init, "finalize": "", "libs": [],
            "x": x, "y": y, "wires": wires if wires is not None else [[] for _ in range(outputs)]}


def debug(z, x, y, name, active=True, complete="payload"):
    return {"id": nid("d"), "type": "debug", "z": z, "name": name, "active": active, "tosidebar": True,
            "console": False, "tostatus": True, "complete": complete, "targetType": "msg",
            "statusVal": "payload", "statusType": "auto", "x": x, "y": y, "wires": []}


def inject(z, x, y, name, payload, cmd, crontab="", wires=None):
    """payload is a dict sent as JSON to <base>/cmd/<cmd>."""
    return {"id": nid("j"), "type": "inject", "z": z, "name": name,
            "props": [{"p": "payload"}, {"p": "cmd", "v": cmd, "vt": "str"}],
            "repeat": "", "crontab": crontab, "once": False, "onceDelay": 0.1, "topic": "",
            "payload": json.dumps(payload, ensure_ascii=False), "payloadType": "json",
            "x": x, "y": y, "wires": [wires or []]}


# Every flow that talks to the board goes through this: it adds the topic.
TO_BOARD_JS = r"""// msg.cmd = "led", "lcd", "rgb", "vision", "compass/reset" ...
// msg.payload = an object (sent as JSON) or "a=1&b=2"
const base = flow.get('base') || global.get('cuee_base');
if (!base) {
    node.warn('No board seen yet: wait for the first telemetry message.');
    node.status({fill: 'red', shape: 'ring', text: 'no board yet'});
    return null;
}
msg.topic = base + '/cmd/' + msg.cmd;
node.status({fill: 'green', shape: 'dot', text: msg.cmd});
return msg;"""

REMEMBER_JS = r"""// "cuee/e84-1a2b3c/telemetry" -> "cuee/e84-1a2b3c"
const base = msg.topic.replace(/\/[^/]+$/, '');
flow.set('base', base);
global.set('cuee_base', base);
node.status({fill: 'green', shape: 'dot', text: base});
return msg;"""


# --------------------------------------------------------------------------- #
# flow 1: core nodes only
# --------------------------------------------------------------------------- #
def basic_flow():
    z = nid("t")
    b = nid("b")
    out = mqtt_out(z, 1110, 300, b)
    to_board = func(z, 900, 300, "add board topic", TO_BOARD_JS, wires=[[out["id"]]])

    tele_dbg = debug(z, 700, 100, "telemetry", active=False)
    remember = func(z, 470, 160, "remember board", REMEMBER_JS, wires=[[]])

    presence = func(z, 700, 200, "presence -> LCD toast", r"""// rising edge of radar_presence -> a Thai toast on the LCD
const p = msg.payload.radar_presence === 1 || msg.payload.radar_presence === true;
const was = context.get('was') || false;
context.set('was', p);
if (!p || was) return null;
const t = msg.payload.temp_c;
const extra = (typeof t === 'number') ? ' (' + t.toFixed(1) + ' °C)' : '';
return {cmd: 'lcd', payload: {toast: 'มีคนเข้ามาในห้อง' + extra}};""",
                    wires=[[to_board["id"]]])

    person = func(z, 700, 260, "person seen -> LED 1", r"""// the vision model sees a person (score in %) -> LED 1 on, else off
const on = msg.payload.vision_top === 'person' && msg.payload.vision_score >= 60;
if (context.get('on') === on) return null;      // only on change
context.set('on', on);
return {cmd: 'led', payload: {i: 0, on: on ? 1 : 0}};""", wires=[[to_board["id"]]])

    hot = func(z, 700, 320, "too hot -> toast", r"""// over 32 °C -> toast once; back below 31 °C re-arms (hysteresis)
const t = msg.payload.temp_c;
if (typeof t !== 'number') return null;
let armed = context.get('armed');
if (armed === undefined) armed = true;
if (armed && t > 32) {
    context.set('armed', false);
    return {cmd: 'lcd', payload: {toast: 'ร้อนเกินไป ' + t.toFixed(1) + ' °C'}};
}
if (!armed && t < 31) context.set('armed', true);
return null;""", wires=[[to_board["id"]]])

    csv = {"id": nid("v"), "type": "csv", "z": z, "name": "to CSV row", "spec": "rfc", "sep": ",",
           "hdrin": "", "hdrout": "once", "multi": "one", "ret": "\\n", "temp": "",
           "skip": "0", "strings": True, "include_empty_strings": "", "include_null_values": "",
           "x": 910, "y": 400, "wires": [[]]}
    fil = {"id": nid("w"), "type": "file", "z": z, "name": "append cuee-e84-log.csv",
           "filename": "cuee-e84-log.csv", "filenameType": "str", "appendNewline": False,
           "createDir": True, "overwriteFile": "false", "encoding": "utf8", "d": True,
           "x": 1140, "y": 400, "wires": [[]]}
    csv["wires"] = [[fil["id"]]]
    pick = func(z, 700, 400, "pick columns", r"""// one row per telemetry message; enable the file node to start logging
const t = msg.payload;
msg.columns = 'time,temp_c,humidity_pct,pressure_hpa,heading_deg,sound_dbfs,radar_presence,vision_top,vision_score';
msg.payload = {
    time: t.time || new Date().toISOString(), temp_c: t.temp_c, humidity_pct: t.humidity_pct,
    pressure_hpa: t.pressure_hpa, heading_deg: t.heading_deg, sound_dbfs: t.sound_dbfs,
    radar_presence: t.radar_presence, vision_top: t.vision_top, vision_score: t.vision_score
};
return msg;""", wires=[[csv["id"]]])

    tele = mqtt_in(z, 160, 200, BASE + "/telemetry", b, "telemetry", "json",
                   [remember["id"], tele_dbg["id"], presence["id"], person["id"], hot["id"], pick["id"]])

    status_dbg = debug(z, 420, 500, "online / offline")
    status = mqtt_in(z, 160, 500, BASE + "/status", b, "status", "utf8", [status_dbg["id"]])
    event_dbg = debug(z, 420, 560, "rule events (from the board)", complete="payload")
    event = mqtt_in(z, 160, 560, BASE + "/event", b, "rule events", "json", [event_dbg["id"]])
    ai_dbg = debug(z, 420, 680, "on-board AI result changed")
    ai_in = mqtt_in(z, 160, 680, BASE + "/ai", b, "AI results", "json", [ai_dbg["id"]])
    reply_dbg = debug(z, 420, 620, "command replies", complete="true")
    reply = mqtt_in(z, 160, 620, BASE + "/reply/#", b, "replies", "json", [reply_dbg["id"]])

    injects = [
        inject(z, 640, 700, "LED 1 toggle", {"i": 0, "toggle": 1}, "led"),
        inject(z, 640, 740, "LCD toast (Thai)", {"toast": "สวัสดีจาก Node-RED"}, "lcd"),
        inject(z, 640, 780, "LCD: Vision page", {"page": 5}, "lcd"),
        inject(z, 640, 820, "RGB matrix: radar mode", {"mode": 3}, "rgb"),
        inject(z, 640, 860, "Vision: detect people", {"enable": 1, "mode": "detect"}, "vision"),
        inject(z, 640, 900, "Compass: recalibrate", {"go": 1}, "compass/reset"),
        inject(z, 640, 940, "18:00 every day: LED 2 on", {"i": 1, "on": 1}, "led", crontab="00 18 * * *"),
    ]
    for n in injects:
        n["wires"] = [[to_board["id"]]]

    nodes = [
        tab(z, "CUEE E84 - basic", "Core nodes only. Edit the broker node, deploy, and watch the debug sidebar.\n"
            "Topics: cuee/+/telemetry, status, event, reply/#; commands go to <base>/cmd/<name>.\n"
            "Enable remote commands on the board (MQTT card, 'commands') for the action flows."),
        comment(z, 170, 60, "1. Edit 'MQTT broker (edit me)' to the broker your board uses, then Deploy",
                "Board MQTT card -> host/port. Topics assume the default base cuee/<id>."),
        tele, tele_dbg, remember, presence, person, hot, pick, csv, fil, to_board, out,
        comment(z, 920, 360, "Data logging (enable the file node)", "Writes into the Node-RED working dir."),
        status, status_dbg, event, event_dbg, reply, reply_dbg, ai_in, ai_dbg,
        comment(z, 640, 660, "Click to send a command to the board"),
    ] + injects + [broker_node(b)]
    return nodes


# --------------------------------------------------------------------------- #
# flow 2: Dashboard 2.0
# --------------------------------------------------------------------------- #
def ui_widget(kind, z, g, x, y, order, width, height, **kw):
    n = {"id": nid("u"), "type": kind, "z": z, "group": g, "order": order, "width": str(width),
         "height": str(height), "className": "", "x": x, "y": y, "wires": []}
    n.update(kw)
    return n


def gauge(z, g, x, y, order, title, units, mn, mx, segs, gtype="gauge-34"):
    return ui_widget("ui-gauge", z, g, x, y, order, 3, 3, name=title, value="payload", valueType="msg",
                     gtype=gtype, gstyle="rounded", title=title, alwaysShowTitle=False,
                     floatingTitlePosition="top-left", units=units, icon="", prefix="", suffix="",
                     segments=[{"from": str(f), "color": c} for f, c in segs], min=mn, max=mx,
                     sizeThickness=16, sizeGap=4, sizeKeyThickness=8, styleRounded=True, styleGlow=False)


def text(z, g, x, y, order, label, width=6):
    return ui_widget("ui-text", z, g, x, y, order, width, 1, name=label, label=label,
                     format="{{msg.payload}}", layout="row-spread", style=False, font="", fontSize=16,
                     color="#717171", wrapText=False, value="payload", valueType="msg")


def dashboard_flow():
    z = nid("t")
    b = nid("b")
    base = {"id": nid("ub"), "type": "ui-base", "name": "CUEE E84", "path": "/dashboard", "appIcon": "",
            "includeClientData": True, "acceptsClientConfig": ["ui-notification", "ui-control"],
            "showPathInSidebar": False, "headerContent": "page", "navigationStyle": "default",
            "titleBarStyle": "default", "showReconnectNotification": True, "notificationDisplayTime": 1,
            "showDisconnectNotification": True, "allowInstall": False}
    theme = {"id": nid("uh"), "type": "ui-theme", "name": "CUEE orange",
             "colors": {"surface": "#1b1e24", "primary": "#f7883a", "bgPage": "#111318",
                        "groupBg": "#1b1e24", "groupOutline": "#2e333c"},
             "sizes": {"density": "default", "pagePadding": "12px", "groupGap": "12px",
                       "groupBorderRadius": "8px", "widgetGap": "12px"}}
    page = {"id": nid("up"), "type": "ui-page", "name": "AIoT PSoC Edge E84", "ui": base["id"], "path": "/e84",
            "icon": "chip", "layout": "grid", "theme": theme["id"],
            "breakpoints": [{"name": "Default", "px": "0", "cols": "3"}, {"name": "Tablet", "px": "576", "cols": "6"},
                            {"name": "Small Desktop", "px": "768", "cols": "9"},
                            {"name": "Desktop", "px": "1024", "cols": "12"}],
            "order": 1, "className": "", "visible": "true", "disabled": "false"}

    def group(name, order, width=6):
        return {"id": nid("ug"), "type": "ui-group", "name": name, "page": page["id"], "width": str(width),
                "height": "1", "order": order, "showTitle": True, "className": "", "visible": "true",
                "disabled": "false", "groupType": "default"}

    g_env, g_mot, g_ai, g_ctl, g_dev = (group("Environment", 1), group("Motion", 2), group("Presence & vision", 3),
                                        group("Control", 4), group("Board", 5))
    g_ml = group("On-board AI (AI Studio)", 6)

    # outputs of the splitter, in this order
    w_temp = gauge(z, g_env["id"], 760, 60, 1, "Temperature", "°C", 0, 50,
                   [(0, "#5cd3ff"), (18, "#5cd65c"), (30, "#f7883a"), (35, "#ea5353")])
    w_hum = gauge(z, g_env["id"], 760, 100, 2, "Humidity", "%", 0, 100,
                  [(0, "#f7883a"), (30, "#5cd65c"), (70, "#5cd3ff")])
    w_pres = text(z, g_env["id"], 760, 140, 3, "Pressure (hPa)")
    w_chart = ui_widget("ui-chart", z, g_env["id"], 760, 180, 4, 6, 6, name="history", label="Last hour",
                        chartType="line", category="topic", categoryType="msg", xAxisLabel="",
                        xAxisProperty="", xAxisPropertyType="timestamp", xAxisType="time", xAxisFormat="",
                        xAxisFormatType="auto", xmin="", xmax="", yAxisLabel="", yAxisProperty="payload",
                        yAxisPropertyType="msg", ymin="", ymax="", bins=10, action="append", stackSeries=False,
                        pointShape="false", pointRadius=4, showLegend=True, removeOlder=1, removeOlderUnit="3600",
                        removeOlderPoints="", colors=["#f7883a", "#5cd3ff", "#5cd65c", "#ea5353", "#a77bf3",
                                                      "#ffd166", "#06d6a0", "#ef476f", "#118ab2"],
                        textColor=["#aaaaaa"], textColorDefault=False, gridColor=["#2e333c"],
                        gridColorDefault=False, interpolation="smooth")
    w_head = gauge(z, g_mot["id"], 760, 240, 1, "Heading", "°", 0, 360, [(0, "#f7883a")], gtype="gauge-half")
    w_tilt = text(z, g_mot["id"], 760, 280, 2, "Pitch / roll")
    w_pres2 = text(z, g_ai["id"], 760, 320, 1, "Radar")
    w_vis = text(z, g_ai["id"], 760, 360, 2, "Camera sees")
    w_snd = gauge(z, g_ai["id"], 760, 400, 3, "Sound", "dBFS", -90, 0,
                  [(-90, "#5cd65c"), (-30, "#f7883a"), (-10, "#ea5353")], gtype="gauge-half")
    w_led1 = ui_widget("ui-switch", z, g_ctl["id"], 760, 440, 1, 3, 1, name="LED 1", label="LED 1",
                       passthru=False, decouple="false", topic="led0", topicType="str", style="",
                       layout="row-spread", clickableArea="switch", onvalue="true", onvalueType="bool",
                       onicon="", oncolor="", offvalue="false", offvalueType="bool", officon="", offcolor="")
    w_led2 = dict(w_led1, id=nid("u"), name="LED 2", label="LED 2", topic="led1", order=2, y=480)
    w_rgb = ui_widget("ui-dropdown", z, g_ctl["id"], 760, 520, 3, 6, 1, name="RGB matrix", label="RGB matrix",
                      tooltip="", passthru=False, multiple=False, chips=False, clearable=False,
                      options=[{"label": l, "value": i, "type": "num"} for i, l in
                               enumerate(["Manual", "Pots", "Compass", "Radar", "Sound"])],
                      payload="", topic="rgb", topicType="str", typeIsComboBox=True, msgTrigger="onChange")
    w_board = text(z, g_dev["id"], 760, 560, 1, "Board")
    w_up = text(z, g_dev["id"], 760, 600, 2, "Uptime")
    w_aim = text(z, g_ml["id"], 760, 630, 1, "Motion")
    w_ais = text(z, g_ml["id"], 760, 650, 2, "Sound")
    w_air = text(z, g_ml["id"], 760, 670, 3, "Radar")
    w_mb = text(z, g_dev["id"], 760, 690, 3, "Modbus")

    split = func(z, 450, 300, "split telemetry", r"""// one output per widget (see the wires); null = leave as is
const t = msg.payload;
const n = (v, d) => (typeof v === 'number') ? Number(v.toFixed(d)) : null;
const m = (p) => (p === null) ? null : {payload: p};
const chart = [];
if (typeof t.temp_c === 'number') chart.push({topic: 'Temperature °C', payload: n(t.temp_c, 1)});
if (typeof t.humidity_pct === 'number') chart.push({topic: 'Humidity %', payload: n(t.humidity_pct, 1)});
let vis = t.vision_top ? (t.vision_top + ' ' + t.vision_score + '%') : '-';
if (typeof t.vision_objects === 'number' && t.vision_objects > 0) vis += ' (' + t.vision_objects + ' objects)';
const pres = (t.radar_presence === null || t.radar_presence === undefined) ? 'no radar'
           : (t.radar_presence ? 'someone is here' : 'empty') + ' - motion ' + t.radar_motion;
const up = Math.floor((t.uptime_s || 0) / 3600) + ' h ' + Math.floor(((t.uptime_s || 0) % 3600) / 60) + ' min';
return [
    m(n(t.temp_c, 1)), m(n(t.humidity_pct, 0)), m(n(t.pressure_hpa, 1)), chart,
    m(n(t.heading_deg, 0)), m(n(t.pitch_deg, 0) + '° / ' + n(t.roll_deg, 0) + '°'),
    {payload: pres}, {payload: vis}, m(n(t.sound_dbfs, 0)),
    Array.isArray(t.led) ? {payload: !!t.led[0]} : null,
    Array.isArray(t.led) ? {payload: !!t.led[1]} : null,
    (typeof t.rgb_mode === 'number') ? {payload: t.rgb_mode} : null,
    {payload: (flow.get('base') || '?') + (t.time ? ' - ' + t.time : '')},
    {payload: up},
    ...['motion', 'sound', 'radar'].map((s) => ({payload: (t['ai_' + s] == null) ? 'no model'
        : t['ai_' + s] + ' (' + t['ai_' + s + '_score'] + '%)'})),
    {payload: t.mb ? Object.entries(t.mb).map(([k, v]) => k + ' ' + (v === null ? '–' : v)).join(' · ') : 'off'}
];""", outputs=18,
                 wires=[[w["id"]] for w in (w_temp, w_hum, w_pres, w_chart, w_head, w_tilt, w_pres2, w_vis,
                                            w_snd, w_led1, w_led2, w_rgb, w_board, w_up, w_aim, w_ais, w_air, w_mb)])

    out = mqtt_out(z, 1340, 760, b)
    to_board = func(z, 1140, 760, "add board topic", TO_BOARD_JS, wires=[[out["id"]]])
    ctl = func(z, 1000, 480, "control -> command", r"""// widgets -> board commands
if (msg.topic === 'led0' || msg.topic === 'led1') {
    return {cmd: 'led', payload: {i: msg.topic === 'led0' ? 0 : 1, on: msg.payload ? 1 : 0}};
}
if (msg.topic === 'rgb') return {cmd: 'rgb', payload: {mode: msg.payload}};
return null;""", wires=[[to_board["id"]]])
    for w in (w_led1, w_led2, w_rgb):
        w["wires"] = [[ctl["id"]]]

    w_toast = ui_widget("ui-text-input", z, g_ctl["id"], 760, 660, 4, 6, 1, name="toast", label="Message on the LCD",
                        topic="lcd", topicType="str", mode="text", tooltip="", delay=300, passthru=False,
                        sendOnDelay=False, sendOnBlur=False, sendOnEnter=True, clearable=True, sendOnClear=False,
                        icon="message-text", iconPosition="left", iconInnerPosition="inside")
    w_cal = ui_widget("ui-button", z, g_ctl["id"], 760, 700, 5, 3, 1, name="calibrate", label="Calibrate compass",
                      emulateClick=False, tooltip="", color="", bgcolor="", icon="compass", iconPosition="left",
                      payload="{\"go\":1}", payloadType="json", topic="compass/reset", topicType="str",
                      buttonColor="", textColor="", iconColor="", enableClick=True, enablePointerdown=False,
                      pointerdownPayload="", pointerdownPayloadType="str", enablePointerup=False,
                      pointerupPayload="", pointerupPayloadType="str")
    w_det = dict(w_cal, id=nid("u"), name="detect", label="Detect people", icon="eye", order=6, y=740,
                 payload="{\"enable\":1,\"mode\":\"detect\"}", topic="vision")
    cmd2 = func(z, 1000, 700, "text / buttons -> command", r"""if (msg.topic === 'lcd') {
    if (!msg.payload) return null;
    return {cmd: 'lcd', payload: {toast: String(msg.payload).slice(0, 120)}};
}
return {cmd: msg.topic, payload: msg.payload};""", wires=[[to_board["id"]]])
    for w in (w_toast, w_cal, w_det):
        w["wires"] = [[cmd2["id"]]]

    note = {"id": nid("u"), "type": "ui-notification", "z": z, "ui": base["id"], "position": "top right",
            "colorDefault": False, "color": "#f7883a", "displayTime": "5", "showCountdown": True, "outputs": 0,
            "allowDismiss": True, "dismissText": "Close", "allowConfirm": False, "confirmText": "Confirm",
            "showInput": False, "inputType": "text", "inputLabel": "", "raw": False, "className": "",
            "name": "rule events", "x": 760, "y": 820, "wires": []}
    ev_fmt = func(z, 450, 820, "event -> popup", r"""const e = msg.payload || {};
return {payload: (e.rule ? e.rule + ': ' : '') + (e.text || '')};""", wires=[[note["id"]]])
    st_fmt = func(z, 450, 880, "status -> popup", r"""const was = context.get('s');
context.set('s', msg.payload);
if (was === msg.payload) return null;
return {payload: 'Board ' + msg.payload};""", wires=[[note["id"]]])

    remember = func(z, 450, 220, "remember board", REMEMBER_JS, wires=[[]])
    tele = mqtt_in(z, 160, 260, BASE + "/telemetry", b, "telemetry", "json", [remember["id"], split["id"]])
    ev = mqtt_in(z, 160, 820, BASE + "/event", b, "rule events", "json", [ev_fmt["id"]])
    st = mqtt_in(z, 160, 880, BASE + "/status", b, "status", "utf8", [st_fmt["id"]])

    nodes = [
        tab(z, "CUEE E84 - dashboard", "Needs @flowfuse/node-red-dashboard (Manage palette -> Install).\n"
            "Open http://<node-red>:1880/dashboard after deploying."),
        comment(z, 190, 60, "Edit 'MQTT broker (edit me)', Deploy, open /dashboard",
                "If you also imported the basic flow, both use the same broker node name; that is fine."),
        tele, remember, split, w_temp, w_hum, w_pres, w_chart, w_head, w_tilt, w_pres2, w_vis, w_snd,
        w_led1, w_led2, w_rgb, w_board, w_up, w_aim, w_ais, w_air, w_mb, ctl, w_toast, w_cal, w_det, cmd2, to_board, out,
        ev, ev_fmt, st, st_fmt, note,
        broker_node(b), base, theme, page, g_env, g_mot, g_ai, g_ctl, g_dev, g_ml,
    ]
    return nodes


def main():
    for name, nodes in (("cuee-e84-basic.json", basic_flow()), ("cuee-e84-dashboard.json", dashboard_flow())):
        with open(os.path.join(HERE, name), "w", encoding="utf-8") as f:
            json.dump(nodes, f, ensure_ascii=False, indent=2)
            f.write("\n")
        print("wrote", name, len(nodes), "nodes")


if __name__ == "__main__":
    main()
