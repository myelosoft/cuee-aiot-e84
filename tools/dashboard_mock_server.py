#!/usr/bin/env python3
# Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
# SPDX-License-Identifier: Apache-2.0
"""Fake board for working on the web dashboard without hardware.

    python3 tools/dashboard_mock_server.py            # then open http://127.0.0.1:8765/
    python3 tools/dashboard_mock_server.py --port 9000
    python3 tools/dashboard_mock_server.py path/to/dashboard.html

No board and no ModusToolbox needed: only Python 3 (no extra packages).

Serves dashboard.html and answers every /api/... call with moving test data.
After editing the page, run `python3 tools/embed_web.py` and rebuild.
"""
import http.server, json, math, os, random, struct, time, sys, urllib.parse
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from embed_web import build_html          # dashboard.html with its .js inlined
if any(a in ('-h', '--help') for a in sys.argv[1:]):
    print(__doc__)
    sys.exit(0)
PORT = 8765
_args = sys.argv[1:]
if '--port' in _args:
    i = _args.index('--port')
    PORT = int(_args[i + 1])
    del _args[i:i + 2]
_default = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'proj_cm33_ns', 'web', 'dashboard.html')
HTML = build_html(_args[0] if _args else _default)
T0 = time.time()
STATE = {'led': [0, 1], 'rgb_mode': 1, 'page': 0, 'scan_id': 0, 'busy': 0,
         'vis': 0, 'vmode': 'detect', 'conf': 35, 'opts': 4,
         'mqtt': {'enable': True, 'host': 'broker.emqx.io', 'port': 8883, 'tls': 1, 'user': '', 'has_pass': False,
                  'id': '', 'base': '', 'interval': 5, 'ha': False, 'cmd': True, 'custom_ca': False},
         'rules_text': 'name=someone in&if=radar_presence&op=eq&v=1&hold=2&cool=30&a1=toast&a1x=%E0%B8%A1%E0%B8%B5%E0%B8%84%E0%B8%99%E0%B8%A1%E0%B8%B2+{temp_c}%C2%B0C&a2=mqtt&e1=led&e1x=i%3D1%26on%3D0\n',
         'rules_live': {}, 'tz': 420, 'server': 'pool.ntp.org', 'files': {'wifi.cfg': 31, 'mqtt.cfg': 142}, 'writes': 3}

# Same table, same order as k_vars[] in proj_cm33_ns/services/rules.c
VARS = [
    ('temp_c', 'Temperature', '°C', 'num'), ('humidity_pct', 'Humidity', '%', 'num'),
    ('pressure_hpa', 'Pressure', 'hPa', 'num'), ('heading_deg', 'Compass heading', '°', 'num'),
    ('pitch_deg', 'Tilt (pitch)', '°', 'num'), ('roll_deg', 'Tilt (roll)', '°', 'num'),
    ('accel_g', 'Acceleration (shake)', 'g', 'num'), ('pot1', 'Knob VR1', '%', 'num'),
    ('pot2', 'Knob VR2', '%', 'num'), ('pot3', 'Knob VR3', '%', 'num'), ('pot4', 'Knob VR4', '%', 'num'),
    ('sw5', 'Button SW5', '', 'bool'), ('sw6', 'Button SW6', '', 'bool'),
    ('cap_btn0', 'CapSense button 0', '', 'bool'), ('cap_btn1', 'CapSense button 1', '', 'bool'),
    ('cap_slider', 'CapSense slider', '', 'num'), ('radar_presence', 'Radar: someone there', '', 'bool'),
    ('radar_motion', 'Radar motion', '', 'num'), ('sound_dbfs', 'Sound level', 'dBFS', 'num'),
    ('vision_top', 'Camera sees', '', 'text'), ('vision_score', 'Camera confidence', '%', 'num'),
    ('vision_objects', 'Objects detected', '', 'num'),
    ('ai_motion', 'AI: motion', '', 'text'), ('ai_motion_score', 'AI: motion confidence', '%', 'num'),
    ('ai_sound', 'AI: sound', '', 'text'), ('ai_sound_score', 'AI: sound confidence', '%', 'num'),
    ('ai_radar', 'AI: radar', '', 'text'), ('ai_radar_score', 'AI: radar confidence', '%', 'num'),
    ('mb1', 'Modbus 1', '', 'num'), ('mb2', 'Modbus 2', '', 'num'), ('mb3', 'Modbus 3', '', 'num'), ('mb4', 'Modbus 4', '', 'num'),
    ('mb5', 'Modbus 5', '', 'num'), ('mb6', 'Modbus 6', '', 'num'), ('mb7', 'Modbus 7', '', 'num'), ('mb8', 'Modbus 8', '', 'num'),
    ('rssi_dbm', 'Wi-Fi signal', 'dBm', 'num'),
    ('mqtt_connected', 'MQTT connected', '', 'bool'), ('hour', 'Time: hour', '', 'num'),
    ('minute', 'Time: minute', '', 'num'), ('weekday', 'Day (0 = Sunday)', '', 'num'), ('uptime_s', 'Uptime', 's', 'num'),
]
ACTIONS = ['led', 'rgb', 'toast', 'page', 'mqtt', 'vision', 'compass']
OPS = ['gt', 'lt', 'ge', 'le', 'eq', 'ne']


# ------------------------------------------------------------------ AI (mock)
try:
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'ai'))
    import cuee_ai as CAI                 # numpy: live predictions from uploaded models
except Exception:                          # noqa: BLE001 - optional
    CAI = None
AI_RAW = {'motion': 2400, 'sound': 32000, 'radar': 2560}
AI_MODELS = {}                             # src -> parsed model
AI_SCENE = {'motion': 'auto', 'sound': 'auto', 'radar': 'auto'}
AI_AUTO = {'motion': ['idle', 'wave', 'shake'], 'sound': ['quiet', 'clap', 'whistle'], 'radar': ['empty', 'wave', 'approach']}


def ai_scene(src):
    s = AI_SCENE[src]
    return AI_AUTO[src][int(time.time() / 5) % 3] if s == 'auto' else s


def ai_window(src, label):
    """Synthetic sensor window in the board's capture format (no numpy needed)."""
    r = random.Random()
    tau = 2 * math.pi
    if src == 'motion':
        f = r.uniform(1.5, 2.5) if label == 'wave' else r.uniform(4, 5)
        ph = r.uniform(0, 6)
        out = []
        for i in range(100):
            t = i / 50
            v = [r.gauss(0, .05) for _ in range(6)]
            v[2] += 9.81
            if label == 'wave':
                v[1] += 6 * math.sin(tau * f * t + ph); v[5] += 120 * math.cos(tau * f * t)
            elif label == 'shake':
                v[0] += 10 * math.sin(tau * f * t + ph); v[3] += 200 * math.sin(tau * f * t)
            out += v
        return struct.pack('<600f', *out)
    if src == 'sound':
        s = [r.gauss(0, 200) for _ in range(16000)]
        if label == 'whistle':
            f0 = r.uniform(2500, 3000)
            for i in range(16000):
                t = i / 16000; s[i] += 5000 * math.sin(tau * (f0 * t + 400 * t * t))
        elif label == 'clap':
            i0 = r.randint(500, 14000)
            for j in range(800):
                s[i0 + j] += r.gauss(0, 9000) * math.exp(-j / 150)
        return struct.pack('<16000h', *[max(-32768, min(32767, int(v))) for v in s])
    out = []
    for t in range(20):
        row = [50 + 400 * math.exp(-b / 6) + r.gauss(0, 3) for b in range(32)]
        if label == 'approach':
            row[max(24 - t, 0)] += 300
        elif label == 'wave':
            for b in (6, 7, 8):
                row[b] += 200 * (1 + math.sin(tau * 3 * t / 20))
        out += [max(v, 0) for v in row]
    return struct.pack('<640f', *out)


def ai_state():
    out = {'alive': True}
    for src in ('motion', 'sound', 'radar'):
        m = AI_MODELS.get(src)
        if not m:
            out[src] = {'loaded': False, 'data': True}
            continue
        if CAI:
            p = CAI.predict(m, CAI.features(src, ai_window(src, ai_scene(src))))
            prob = [int(round(100 * v)) for v in p]
        else:
            prob = [100 if i == 0 else 0 for i in range(len(m['labels']))]
        top = max(range(len(prob)), key=lambda i: prob[i])
        thr = int(round(100 * m['threshold']))
        out[src] = {'loaded': True, 'data': True, 'model': m['name'], 'threshold': thr, 'labels': m['labels'],
                    'prob': prob, 'top': top if prob[top] >= thr else -1, 'score': prob[top],
                    'runs': int(time.time()) % 100000, 'infer_us': {'motion': 310, 'sound': 2900, 'radar': 640}[src]}
    return out


# ------------------------------------------------------------------ Modbus (mock bus: XY-MD02 at 1, a meter at 7)
MB = {'port': {'en': False, 'baud': 9600, 'parity': 'N', 'stop': 1, 'tmo': 300, 'mqttw': False},
      'points': [], 'vals': {}, 'log': [], 'stats': dict(tx=0, ok=0, timeout=0, crc=0, exception=0, other=0),
      'scan': {'running': False, 'from': 0, 'to': 0, 'at': 0, 'found': []}, 'hold1': {0x101: 1, 0x102: 0},
      'hold7': {i: i * 100 for i in range(10)}}
MB_ERR = {1: 'exception 1: illegal function', 2: 'exception 2: illegal data address', -1: 'no answer (timeout)'}


def mb_crc(b):
    c = 0xFFFF
    for x in b:
        c ^= x
        for _ in range(8):
            c = (c >> 1) ^ 0xA001 if c & 1 else c >> 1
    return bytes(b) + bytes([c & 255, c >> 8])


def mb_slave(slave, fc, addr, n):
    """-> (registers list, exception code or None, or -1 for silence)"""
    t = time.time()
    if slave == 1:
        if fc == 4 and 1 <= addr and addr + n <= 3:
            regs = [0, int(round((27.3 + 0.4 * math.sin(t / 30)) * 10)), int(round((61 + 3 * math.sin(t / 50)) * 10))]
            return regs[addr:addr + n], None
        if fc == 3 and 0x101 <= addr and addr + n <= 0x103:
            return [MB['hold1'][a] for a in range(addr, addr + n)], None
        return [], (1 if fc not in (3, 4, 6) else 2)
    if slave == 7:
        if fc == 3 and addr + n <= 12:
            r = dict(MB['hold7']); r[10], r[11] = 0x4060, 0
            return [r.get(a, 0) for a in range(addr, addr + n)], None
        return [], 2
    return [], -1


def mb_xfer(slave, fc, addr, n=1, values=()):
    if fc in (1, 2, 3, 4):
        tx = mb_crc([slave, fc, addr >> 8, addr & 255, n >> 8, n & 255])
    elif fc in (5, 6):
        v = values[0] & 0xFFFF if fc == 6 else (0xFF00 if values[0] else 0)
        tx = mb_crc([slave, fc, addr >> 8, addr & 255, v >> 8, v & 255])
    else:
        body = [slave, 16, addr >> 8, addr & 255, 0, len(values), 2 * len(values)]
        for v in values:
            body += [(v >> 8) & 255, v & 255]
        tx = mb_crc(body)
    MB['stats']['tx'] += 1
    MB['log'].append((time.time(), 'T', tx))
    if fc in (5, 6, 16):
        tgt = MB['hold1'] if slave in (0, 1) else MB['hold7']
        for i, v in enumerate(values):
            tgt[addr + i] = v & 0xFFFF
        if slave == 0:
            return tx, b'', [], 0
        regs, exc = [], None
        if slave not in (1, 7):
            exc = -1
        rx = tx[:6] if fc != 16 else bytes([slave, 16, addr >> 8, addr & 255, 0, len(values)])
        rx = mb_crc(rx) if exc is None else b''
    else:
        regs, exc = mb_slave(slave, fc, addr, n)
        if exc is None:
            data = b''.join(bytes([(r >> 8) & 255, r & 255]) for r in regs)
            rx = mb_crc(bytes([slave, fc, len(data)]) + data)
        elif exc == -1:
            rx = b''
        else:
            rx = mb_crc([slave, fc | 0x80, exc])
    if rx:
        MB['log'].append((time.time(), 'R', rx))
    MB['log'] = MB['log'][-16:]
    err = 0 if exc is None else exc
    MB['stats']['ok' if err == 0 else ('timeout' if err == -1 else 'exception')] += 1
    return tx, rx, regs, err


def mb_poll():
    if not MB['port']['en']:
        return
    for p in MB['points']:
        v = MB['vals'].setdefault(p['name'], {'next': 0})
        if time.time() < v['next']:
            continue
        v['next'] = time.time() + p['every']
        cnt = 1 if p['type'] in ('u16', 's16', 'bit') else 2
        tx, rx, regs, err = mb_xfer(p['slave'], p['fc'], p['addr'], cnt)
        v['polls'] = v.get('polls', 0) + 1
        if err == 0 and regs:
            raw = regs[0]
            if p['type'] == 's16' and raw > 32767:
                raw -= 65536
            elif p['type'] == 'f32':
                raw = struct.unpack('>f', struct.pack('>HH', regs[0], regs[1]))[0]
            elif p['type'] in ('u32', 's32'):
                raw = (regs[0] << 16) | regs[1]
            v.update(ok=True, value=round(raw * float(p['scale']), 3), t=time.time(), error='')
        else:
            v.update(ok=False, error=MB_ERR.get(err, 'error'), fails=v.get('fails', 0) + 1)


def mb_json():
    mb_poll()
    sc = MB['scan']
    if sc['running']:
        for s in range(sc['at'], sc['to'] + 1):
            tx, rx, regs, err = mb_xfer(s, sc['fc'], sc['addr'], 1)
            if err != -1:
                sc['found'].append({'slave': s, 'answer': 'ok' if err == 0 else MB_ERR.get(err, 'exception')})
        sc['at'] = sc['to']
        sc['running'] = False
    now = time.time()
    pts = []
    for p in MB['points']:
        v = MB['vals'].get(p['name'], {})
        fresh = MB['port']['en'] and v.get('t') and now - v['t'] < 3 * p['every'] + 5
        pts.append(dict(p, value=v.get('value') if fresh else None, ok=v.get('ok', False), error=v.get('error', ''),
                        age_s=int(now - v['t']) if v.get('t') else None, polls=v.get('polls', 0), fails=v.get('fails', 0)))
    port = MB['port']
    return dict(port, open=port['en'], actual=port['baud'] if port['en'] else 0,
                status=('open %d %s8%d (real %d baud)' % (port['baud'], port['parity'], port['stop'], port['baud'])) if port['en'] else 'off',
                echo=True if port['en'] else None, stats=MB['stats'], points=pts, scan=sc,
                log=[{'ago_ms': int((now - t) * 1000), 'dir': d, 'n': len(b), 'hex': ' '.join('%02X' % x for x in b)} for t, d, b in MB['log']])


def mb_req_json(q, write_only):
    try:
        slave = int(q.get('slave', '-1'), 0); fc = int(q.get('fc', '6' if write_only else '3'), 0); addr = int(q.get('addr', '-1'), 0)
    except ValueError:
        return 400, {'ok': False, 'error': 'numbers please'}
    if not 0 <= slave <= 247 or fc not in (1, 2, 3, 4, 5, 6, 16) or not 0 <= addr <= 65535 or (write_only and fc not in (5, 6, 16)):
        return 400, {'ok': False, 'error': 'slave 0..247, fc 1 2 3 4 5 6 16, addr 0..65535'}
    if not MB['port']['en']:
        return 503, {'ok': False, 'error': 'Modbus is off: enable it first'}
    if fc in (5, 6):
        tx, rx, regs, err = mb_xfer(slave, fc, addr, 1, [int(q.get('value', '0'), 0)])
    elif fc == 16:
        tx, rx, regs, err = mb_xfer(slave, fc, addr, 0, [int(x, 0) for x in q.get('values', '').split(',') if x.strip()])
    else:
        tx, rx, regs, err = mb_xfer(slave, fc, addr, int(q.get('count', '1')))
    h = lambda b: ' '.join('%02X' % x for x in b)
    return 200, {'ok': err == 0, 'error': '' if err == 0 else MB_ERR.get(err, 'error'), 'tx': h(tx), 'rx': h(rx), 'values': regs}


def var_now(t):
    lt = time.gmtime(time.time() + STATE['tz'] * 60)
    return {'temp_c': 27.3 + 0.3 * math.sin(t / 5), 'humidity_pct': 63.0, 'pressure_hpa': 1008.42,
            'heading_deg': (t * 20) % 360, 'pitch_deg': 20 * math.sin(t / 2), 'roll_deg': 15 * math.cos(t / 3),
            'accel_g': 1.0, 'pot1': 50 + 49 * math.sin(t), 'pot2': 50, 'pot3': 50, 'pot4': 50,
            'sw5': int(int(t) % 4 == 0), 'sw6': 0, 'cap_btn0': int(int(t) % 3 == 0), 'cap_btn1': 0,
            'cap_slider': int(50 + 50 * math.sin(t)), 'radar_presence': 1 if math.sin(t) > 0 else 0,
            'radar_motion': 20000 + 15000 * math.sin(t), 'sound_dbfs': -45 + 15 * math.sin(t * 2),
            'vision_top': 'sports ball' if STATE['vis'] else '', 'vision_score': 87 if STATE['vis'] else 0,
            'vision_objects': 1 if STATE['vis'] else 0, 'rssi_dbm': -52,
            'ai_motion': '', 'ai_motion_score': 0, 'ai_sound': '', 'ai_sound_score': 0, 'ai_radar': '', 'ai_radar_score': 0,
            **{'mb%d' % (i + 1): (MB['vals'].get(p['name'], {}).get('value') or 0) for i, p in enumerate(MB['points'][:8])},
            **{'mb%d' % (i + 1): 0 for i in range(len(MB['points'][:8]), 8)}, 'mqtt_connected': int(STATE['mqtt']['enable']),
            'hour': lt.tm_hour, 'minute': lt.tm_min, 'weekday': (lt.tm_wday + 1) % 7, 'uptime_s': int(t)}


def fmt(v):
    if isinstance(v, str): return v
    r = round(v, 1)
    return str(int(r)) if r == int(r) else str(r)


def form_get(line, k):
    for part in line.split('&'):
        if '=' in part:
            a, b = part.split('=', 1)
            if a == k: return urllib.parse.unquote_plus(b)
        elif part == k: return ''
    return None


def parse_rules(text):
    """Mirror of rules_set()/parse_line() in rules.c: same checks, same messages."""
    rules, names = [], [v[0] for v in VARS]
    for no, raw in enumerate(text.split('\n'), 1):
        line = raw.rstrip('\r')
        if not line or line.startswith('#'): continue
        if len(line) >= 512: return None, 'line %d too long' % no
        if len(rules) >= 16: return None, 'at most 16 rules'
        g = lambda k: form_get(line, k)
        r = {'name': (g('name') or 'rule')[:23], 'en': g('en') != '0'}
        if g('if') is None: return None, 'line %d: missing if=' % no
        if g('if') not in names: return None, 'line %d: unknown variable' % no
        r['if'] = g('if')
        if g('op') is None: return None, 'line %d: missing op=' % no
        if g('op') not in OPS: return None, 'line %d: op must be gt lt ge le eq ne' % no
        r['op'] = g('op')
        if g('v') is None: return None, 'line %d: missing v=' % no
        r['v'] = g('v')[:23]
        kind = VARS[names.index(r['if'])][3]
        if kind == 'text':
            if r['op'] not in ('eq', 'ne'): return None, 'line %d: text compares with eq or ne only' % no
        else:
            try: float(r['v'])
            except ValueError: return None, 'line %d: v must be a number' % no
        r['if2'] = r['op2'] = r['v2'] = ''
        if g('if2'):
            if g('if2') not in names: return None, 'line %d: unknown variable' % no
            if g('op2') is None: return None, 'line %d: missing op2=' % no
            if g('op2') not in OPS: return None, 'line %d: op must be gt lt ge le eq ne' % no
            if g('v2') is None: return None, 'line %d: missing v2=' % no
            k2 = VARS[names.index(g('if2'))][3]
            if k2 == 'text' and g('op2') not in ('eq', 'ne'): return None, 'line %d: text compares with eq or ne only' % no
            if k2 != 'text':
                try: float(g('v2'))
                except ValueError: return None, 'line %d: v must be a number' % no
            r['if2'], r['op2'], r['v2'] = g('if2'), g('op2'), g('v2')[:23]
        r['hold'] = int(g('hold') or 0); r['cool'] = int(g('cool') or 0)
        for k in ('a1', 'a2', 'e1'):
            a = g(k) or ''
            if a and a not in ACTIONS: return None, 'line %d: unknown action' % no
            r[k] = a; r[k + 'x'] = (g(k + 'x') or '')[:79] if a else ''
        if not (r['a1'] or r['a2'] or r['e1']): return None, 'line %d: no action' % no
        rules.append(r)
    return rules, None


def rules_json(t):
    rules, _ = parse_rules(STATE['rules_text'])
    now = var_now(t)
    live = STATE['rules_live']
    out = []
    def test(var, op, val):
        x, kind = now[var], VARS[[v[0] for v in VARS].index(var)][3]
        if kind == 'text': return (x == val) == (op == 'eq')
        y = float(val)
        return {'gt': x > y, 'lt': x < y, 'ge': x >= y, 'le': x <= y, 'eq': abs(x - y) < 1e-4, 'ne': abs(x - y) >= 1e-4}[op]
    for i, r in enumerate(rules or []):
        c = test(r['if'], r['op'], r['v']) and (not r['if2'] or test(r['if2'], r['op2'], r['v2'])) and r['en']
        st = live.setdefault(r['name'] + str(i), {'cond': False, 'fires': 0, 'last': None})
        if c and not st['cond']:
            st['fires'] += 1; st['last'] = t
        st['cond'] = c
        out.append(dict(r, cond=c, active=c, fires=st['fires'],
                        ago_s=int(t - st['last']) if st['last'] is not None else -1))
    return {'max': 16, 'rules': out, 'actions': ACTIONS,
            'vars': [{'n': n, 'l': ('Modbus: ' + MB['points'][int(n[2:]) - 1]['name']) if n.startswith('mb') and int(n[2:]) <= len(MB['points']) else l,
                      'u': u, 'k': k, 'now': fmt(now[n])} for n, l, u, k in VARS]}


def local_iso():
    tz = STATE['tz']
    lt = time.gmtime(time.time() + tz * 60)
    return time.strftime('%Y-%m-%dT%H:%M:%S', lt) + '%s%02d:%02d' % ('-' if tz < 0 else '+', abs(tz) // 60, abs(tz) % 60)


def vis_box(t):
    """A ball that moves around a synthetic 320x240 scene."""
    cx, cy = 160 + 90 * math.sin(t / 2), 120 + 50 * math.cos(t / 3)
    return [int(cx - 40), int(cy - 40), int(cx + 40), int(cy + 40)]


def vis_frame(t):
    """160x120 RGB565 little-endian: gradient background + an orange ball."""
    x0, y0, x1, y1 = [v // 2 for v in vis_box(t)]
    out = bytearray()
    for y in range(120):
        for x in range(160):
            r, g, b = 20 + x // 3, 40 + y // 2, 90
            if x0 <= x < x1 and y0 <= y < y1 and (x - (x0 + x1) / 2) ** 2 + (y - (y0 + y1) / 2) ** 2 < 400:
                r, g, b = 240, 136, 62
            out += struct.pack('<H', ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3))
    return bytes(out)
class H(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def send(self, code, ctype, body):
        self.send_response(code); self.send_header('Content-Type', ctype)
        self.send_header('Content-Length', str(len(body))); self.end_headers(); self.wfile.write(body)
    def js(self, o): self.send(200, 'application/json', json.dumps(o).encode())
    def do_GET(self): self.route()
    def do_POST(self): self.route()
    def route(self):
        u = urllib.parse.urlparse(self.path); q = dict(urllib.parse.parse_qsl(u.query, keep_blank_values=True)); p = u.path
        n = int(self.headers.get('Content-Length') or 0)
        rawbody = self.rfile.read(n) if n else b''
        t = time.time() - T0
        if p == '/api/ai/capture':
            src = q.get('src', '')
            if src not in AI_RAW:
                return self.send(400, 'application/json', b'{"ok":false,"error":"src=motion|sound|radar"}')
            time.sleep(0 if os.environ.get('MOCK_FAST') else (2.0 if src == 'motion' else 1.0))
            return self.send(200, 'application/octet-stream', ai_window(src, ai_scene(src)))
        if p == '/api/ai/model':
            src = q.get('src', '')
            try:
                if src not in AI_RAW:
                    raise ValueError('src=motion|sound|radar')
                if CAI:
                    m = CAI.read_cai1(rawbody)
                    if m['src'] != src:
                        raise ValueError('model is for another sensor')
                else:
                    if rawbody[:4] != b'CAI1':
                        raise ValueError('not a CAI1 model')
                    m = {'name': 'model', 'labels': ['a', 'b'], 'threshold': 0.6}
                AI_MODELS[src] = m
                STATE['files']['ai_%s.cai' % src] = len(rawbody)
                return self.js({'ok': True})
            except ValueError as e:
                return self.send(400, 'application/json', json.dumps({'ok': False, 'error': str(e)}).encode())
        if p == '/mock/scene':                      # test hook: /mock/scene?motion=wave
            for k in AI_SCENE:
                if k in q:
                    AI_SCENE[k] = q[k]
            return self.js(AI_SCENE)
        body = rawbody.decode('utf-8', 'replace')
        if p == '/api/modbus/points':
            if self.command == 'POST':
                pts = []
                for ln in body.splitlines():
                    if not ln.strip() or ln.startswith('#'):
                        continue
                    d = dict(urllib.parse.parse_qsl(ln, keep_blank_values=True))
                    try:
                        pts.append({'name': d['name'][:15], 'slave': int(d['slave'], 0), 'fc': int(d.get('fc', '3'), 0),
                                    'addr': int(d['addr'], 0), 'type': d.get('type', 'u16'), 'scale': float(d.get('scale') or 1),
                                    'unit': d.get('unit', ''), 'every': int(d.get('every', '2'))})
                    except (KeyError, ValueError) as e:
                        return self.send(400, 'application/json', json.dumps({'ok': False, 'error': 'line %d: %s' % (len(pts) + 1, e)}).encode())
                MB['points'] = pts[:16]; MB['vals'] = {}
                STATE['files']['mbpts.cfg'] = len(body)
                return self.js({'ok': True})
            return self.send(200, 'text/plain', '\n'.join(urllib.parse.urlencode(x) for x in MB['points']).encode())
        if p == '/api/rules':                                  # raw text body, one rule per line
            if self.command == 'POST':
                rules, why = parse_rules(body)
                if why: return self.send(400, 'application/json', json.dumps({'ok': False, 'error': why}).encode())
                STATE['rules_text'] = body; STATE['rules_live'] = {}
                STATE['files']['rules.cfg'] = len(body.encode()); STATE['writes'] += 1
                return self.js({'ok': True})
            return self.js(rules_json(t))
        if body: q.update(dict(urllib.parse.parse_qsl(body, keep_blank_values=True)))
        if p == '/': return self.send(200, 'text/html; charset=utf-8', HTML)
        if p == '/api/state':
            return self.js({'up': int(t), 'cm33': {'valid': 63, 'n': int(t*20), 'acc': [math.sin(t)*2, math.cos(t*1.3)*1.5, 9.7+0.2*math.sin(t*3)],
                'gyr': [10*math.sin(t*2), -5.2, 1.1], 'imu_t': 31.2, 'pitch': 20*math.sin(t/2), 'roll': 15*math.cos(t/3),
                'mag': [22.1, -8.3, 40.2], 'head': (t*20) % 360, 'cal': 1 if t > 8 else 0, 'p': 1008.42, 'bt': 30.1, 'alt': 40.5,
                't': 27.3+0.3*math.sin(t/5), 'rh': 63.0, 'pots': [int(2047+2000*math.sin(t+i)) for i in range(4)],
                'sw5': int(t) % 4 == 0, 'sw6': 0, 'led': STATE['led'], 'heap': 120000, 'heap_min': 98000},
                'cm55': {'ready': 1, 'hb': int(t*20), 'valid': 63, 'b0': int(t) % 3 == 0, 'b1': 0, 'slider': int(50+50*math.sin(t)), 'slider_t': 1,
                'proto': 14, 'sw': 5, 'r_energy': 2.1e6, 'r_motion': 20000+15000*math.sin(t), 'r_pres': 1 if math.sin(t) > 0 else 0,
                'r_frames': int(t*200), 'mic': -45+15*math.sin(t*2), 'mic_pk': -20, 'touch': 0, 'tx': 0, 'ty': 0,
                'page': STATE['page'], 'rgb_mode': STATE['rgb_mode'], 'fps': 31},
                'time': local_iso(),
                'net': {'state': 'connected', 'ssid': 'CUEE-Lab', 'ip': '192.168.1.57', 'rssi': -52, 'ch': 6, 'ap': 0,
                'ap_ssid': 'CUEE-E84-1A2B', 'ap_ip': '', 'clients': 0, 'mac': '00:A0:50:12:1A:2B', 'err': '', 'req': int(t*5)},
                'mqtt': {'state': 'connected' if STATE['mqtt']['enable'] else 'off', 'host': STATE['mqtt']['host'],
                         'base': 'cuee/e84-121a2b', 'tx': int(t / 5) + 21, 'rx': 3}})
        if p == '/api/mqtt' and self.command == 'POST':
            m = STATE['mqtt']
            for k in ('host', 'user', 'id', 'base'):
                if k in q: m[k] = q[k]
            for k in ('port', 'tls', 'interval'):
                if k in q: m[k] = int(q[k])
            for k in ('enable', 'ha', 'cmd'):
                if k in q: m[k] = q[k] == '1'
            if 'pass' in q: m['has_pass'] = q['pass'] != ''
            return self.js({'ok': True})
        if p == '/api/mqtt':
            m = STATE['mqtt']
            on = m['enable']
            return self.js(dict(m, state='connected' if on else 'off', err='', client_id='cuee-e84-121a2b',
                                topic='cuee/e84-121a2b', tx=int(t / 5) + 21 if on else 0, rx=3 if on else 0,
                                connects=1 if on else 0, since_s=int(t) if on else 0))
        if p == '/api/mqtt/ca':
            STATE['mqtt']['custom_ca'] = 'clear' not in q
            return self.js({'ok': True})
        if p == '/api/modbus' and self.command == 'POST':
            port = MB['port']
            port['en'] = q.get('en', '1' if port['en'] else '0') == '1'
            port['baud'] = int(q.get('baud', port['baud'])); port['parity'] = q.get('parity', port['parity'])
            port['stop'] = int(q.get('stop', port['stop'])); port['tmo'] = int(q.get('tmo', port['tmo']))
            port['mqttw'] = q.get('mqttw', '1' if port['mqttw'] else '0') == '1'
            STATE['files']['modbus.cfg'] = 60
            return self.js({'ok': True})
        if p == '/api/modbus':
            return self.js(mb_json())
        if p in ('/api/modbus/request', '/api/modbus/write'):
            code, j = mb_req_json(q, p.endswith('write'))
            return self.send(code, 'application/json', json.dumps(j).encode())
        if p == '/api/modbus/scan':
            MB['scan'] = {'running': True, 'from': int(q.get('from', '1')), 'to': int(q.get('to', '10')), 'fc': int(q.get('fc', '3')),
                          'addr': int(q.get('addr', '0'), 0), 'at': int(q.get('from', '1')), 'found': []}
            return self.js({'ok': True})
        if p == '/api/ai':
            return self.js(ai_state())
        if p == '/api/ai/unload':
            AI_MODELS.pop(q.get('src', ''), None)
            STATE['files'].pop('ai_%s.cai' % q.get('src', ''), None)
            return self.js({'ok': True})
        if p == '/api/time' and self.command == 'POST':
            tz = int(q.get('tz', STATE['tz']))
            if not -720 <= tz <= 840: return self.send(400, 'application/json', b'{"ok":false,"error":"tz -720..840 minutes"}')
            STATE['tz'] = tz; STATE['server'] = q.get('server', STATE['server'])
            STATE['files']['time.cfg'] = 30; STATE['writes'] += 1
            return self.js({'ok': True})
        if p == '/api/time':
            return self.js({'synced': True, 'epoch': int(time.time()), 'local': local_iso(), 'tz': STATE['tz'],
                            'server': STATE['server'], 'last_sync_s': int(t) % 3600})
        if p == '/api/storage':
            return self.js({'ready': True, 'status': 'mounted, 208 blocks of 256 KB', 'total_kb': 53248,
                            'used_kb': 1536 + 4 * len(STATE['files']), 'writes': STATE['writes'], 'errors': 0,
                            'pending': 0, 'guard_parks': STATE['writes'] * 2,
                            'files': [{'name': k, 'size': v} for k, v in sorted(STATE['files'].items())]})
        if p in ('/api/storage/format', '/api/settings/reset'):
            if q.get('confirm') != 'yes':
                return self.send(400, 'application/json', b'{"ok":false,"error":"send confirm=yes"}')
            STATE['files'] = {}; STATE['rules_text'] = ''
            return self.js({'ok': True})
        if p == '/api/wifi/forget':
            STATE['files'].pop('wifi.cfg', None)
            return self.js({'ok': True})
        if p == '/api/info': return self.js({'name': 'AIoT PSoC Edge E84 by NKR ESID CUEE', 'version': '1.5.0', 'built': 'Dec  8 2026 12:00:00', 'cores': 'CM33_S boot | CM33_NS sensors+Wi-Fi+web+MQTT | CM55 LCD+radar+mic+camera+NPU'})
        if p == '/api/led':
            i = int(q.get('i', 0))
            if 'toggle' in q: STATE['led'][i] ^= 1
            return self.js({'ok': True})
        if p == '/api/rgb':
            if 'mode' in q: STATE['rgb_mode'] = int(q['mode'])
            return self.js({'ok': True})
        if p == '/api/lcd':
            if 'page' in q: STATE['page'] = int(q['page'])
            return self.js({'ok': True})
        if p == '/api/vision' and self.command == 'POST':
            if 'enable' in q: STATE['vis'] = int(q['enable'])
            if 'mode' in q: STATE['vmode'] = 'detect' if q['mode'] in ('detect', '1') else 'classify'
            if 'conf' in q: STATE['conf'] = int(q['conf'])
            if 'opts' in q: STATE['opts'] = int(q['opts'])
            return self.js({'ok': True})
        if p == '/api/vision':
            on = STATE['vis']; det = STATE['vmode'] == 'detect'
            return self.js({'state': 'running' if on else 'off', 'mode': STATE['vmode'], 'conf': STATE['conf'],
                'opts': STATE['opts'], 'model': ('yolov8n' if det else 'yolov8n-cls') if on else '',
                'cls_model': 'yolov8n-cls', 'det_model': 'yolov8n', 'input': [256, 192] if det else [160, 160],
                'frames': int(t * 15), 'inferences': int(t * 14), 'result_id': int(t * 14), 'cam_fps': 15.0,
                'fps': 14.2 if det else 15.0, 'npu_ms': 31.4 if det else 17.9, 'pre_ms': 2.6, 'post_ms': 0.6,
                'est_ms': 29.7 if det else 16.6, 'arena': 412000, 'detail': 'running' if on else 'stopped',
                'frame_no': int(t * 5) if on else 0, 'cam': [320, 240],
                'det': [{'label': 'sports ball', 'cls': 32, 'score': 87, 'box': vis_box(t)}] if on and det else [],
                'top': [{'label': 'orange', 'cls': 950, 'prob': 71}, {'label': 'tennis_ball', 'cls': 852, 'prob': 12},
                        {'label': 'lemon', 'cls': 951, 'prob': 6}] if on and not det else []})
        if p == '/api/vision/frame':
            return self.send(200, 'application/octet-stream', vis_frame(t))
        if p == '/api/wifi/scan': STATE['scan_id'] += 1; return self.js({'ok': True})
        if p == '/api/wifi/list':
            return self.js({'busy': 0, 'id': STATE['scan_id'], 'aps': [{'ssid': 'CUEE-Lab', 'rssi': -48, 'ch': 6, 'sec': 1},
                {'ssid': 'EE-Guest', 'rssi': -67, 'ch': 11, 'sec': 0}, {'ssid': 'TrueMove_5G', 'rssi': -80, 'ch': 1, 'sec': 1}]})
        if p.startswith('/api/'): return self.js({'ok': True})
        self.send(404, 'application/json', b'{"ok":false}')
print(f"Mock board running: open http://127.0.0.1:{PORT}/ in your browser (Ctrl+C to stop)", flush=True)
try:
    http.server.ThreadingHTTPServer(('127.0.0.1', PORT), H).serve_forever()
except KeyboardInterrupt:
    print("stopped")
