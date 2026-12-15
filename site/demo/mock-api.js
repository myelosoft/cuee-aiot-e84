/* mock-api.js — a pretend board for the online demo of the web dashboard.
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * Loaded before the real dashboard page (proj_cm33_ns/web/*). It replaces
 * window.fetch for /api/... and answers like the firmware does, with moving
 * test data. JavaScript port of tools/dashboard_mock_server.py; the rule
 * checks mirror proj_cm33_ns/services/rules.c. Nothing leaves the browser.
 */
(function () {
  'use strict';
  const T0 = Date.now() / 1000;
  const now = () => Date.now() / 1000;
  const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

  const STATE = {
    led: [0, 1], rgb_mode: 1, page: 0, scan_id: 0, vis: 0, vmode: 'detect', conf: 35, opts: 4,
    mqtt: { enable: true, host: 'broker.emqx.io', port: 8883, tls: 1, user: '', has_pass: false, id: '', base: '',
            interval: 5, ha: false, cmd: true, custom_ca: false },
    rules_text: [
      'name=someone in&if=radar_presence&op=eq&v=1&hold=2&cool=30&a1=toast&a1x=' +
        encodeURIComponent('มีคนมา {temp_c}°C') + '&a2=mqtt&e1=led&e1x=' + encodeURIComponent('i=1&on=0'),
      'name=Hot room in use&if=temp_c&op=gt&v=30&if2=radar_presence&op2=eq&v2=1&hold=10&cool=60&a1=led&a1x=' +
        encodeURIComponent('i=1&on=1') + '&a2=mqtt&a2x=hot',
      'name=Person seen&if=vision_top&op=eq&v=person&cool=5&a1=led&a1x=' + encodeURIComponent('i=1&on=1') +
        '&e1=led&e1x=' + encodeURIComponent('i=1&on=0'),
    ].join('\n') + '\n',
    rules_live: {}, tz: 420, server: 'pool.ntp.org',
    files: { 'wifi.cfg': 31, 'mqtt.cfg': 142, 'rules.cfg': 260 }, writes: 3,
  };

  /* same table, same order as k_vars[] in proj_cm33_ns/services/rules.c */
  const VARS = [
    ['temp_c', 'Temperature', '°C', 'num'], ['humidity_pct', 'Humidity', '%', 'num'],
    ['pressure_hpa', 'Pressure', 'hPa', 'num'], ['heading_deg', 'Compass heading', '°', 'num'],
    ['pitch_deg', 'Tilt (pitch)', '°', 'num'], ['roll_deg', 'Tilt (roll)', '°', 'num'],
    ['accel_g', 'Acceleration (shake)', 'g', 'num'], ['pot1', 'Knob VR1', '%', 'num'],
    ['pot2', 'Knob VR2', '%', 'num'], ['pot3', 'Knob VR3', '%', 'num'], ['pot4', 'Knob VR4', '%', 'num'],
    ['sw5', 'Button SW5', '', 'bool'], ['sw6', 'Button SW6', '', 'bool'],
    ['cap_btn0', 'CapSense button 0', '', 'bool'], ['cap_btn1', 'CapSense button 1', '', 'bool'],
    ['cap_slider', 'CapSense slider', '', 'num'], ['radar_presence', 'Radar: someone there', '', 'bool'],
    ['radar_motion', 'Radar motion', '', 'num'], ['sound_dbfs', 'Sound level', 'dBFS', 'num'],
    ['vision_top', 'Camera sees', '', 'text'], ['vision_score', 'Camera confidence', '%', 'num'],
    ['vision_objects', 'Objects detected', '', 'num'],
    ['ai_motion', 'AI: motion', '', 'text'], ['ai_motion_score', 'AI: motion confidence', '%', 'num'],
    ['ai_sound', 'AI: sound', '', 'text'], ['ai_sound_score', 'AI: sound confidence', '%', 'num'],
    ['ai_radar', 'AI: radar', '', 'text'], ['ai_radar_score', 'AI: radar confidence', '%', 'num'],
    ['mb1', 'Modbus 1', '', 'num'], ['mb2', 'Modbus 2', '', 'num'], ['mb3', 'Modbus 3', '', 'num'], ['mb4', 'Modbus 4', '', 'num'],
    ['mb5', 'Modbus 5', '', 'num'], ['mb6', 'Modbus 6', '', 'num'], ['mb7', 'Modbus 7', '', 'num'], ['mb8', 'Modbus 8', '', 'num'],
    ['rssi_dbm', 'Wi-Fi signal', 'dBm', 'num'],
    ['mqtt_connected', 'MQTT connected', '', 'bool'], ['hour', 'Time: hour', '', 'num'],
    ['minute', 'Time: minute', '', 'num'], ['weekday', 'Day (0 = Sunday)', '', 'num'], ['uptime_s', 'Uptime', 's', 'num'],
  ];
  const VAR_NAMES = VARS.map((v) => v[0]);
  const ACTIONS = ['led', 'rgb', 'toast', 'page', 'mqtt', 'vision', 'compass', 'modbus'];
  const OPS = ['gt', 'lt', 'ge', 'le', 'eq', 'ne'];

  /* ------------------------------------------------------------ random */
  const gauss = (s) => { let u = 0, v = 0; while (u === 0) u = Math.random(); v = Math.random();
    return s * Math.sqrt(-2 * Math.log(u)) * Math.cos(2 * Math.PI * v); };
  const uni = (a, b) => a + (b - a) * Math.random();

  /* ------------------------------------------------------------ Edge AI */
  const AI_MODELS = {};
  const AI_AUTO = { motion: ['idle', 'wave', 'shake'], sound: ['quiet', 'clap', 'whistle'], radar: ['empty', 'wave', 'approach'] };
  const aiScene = (src) => AI_AUTO[src][Math.floor(now() / 5) % 3];
  /* When the visitor presses Record on a label row in AI Studio, the next windows show the
   * matching scene, so a model trained in the demo really learns something. A label named like
   * a built-in scene (idle, wave, shake, quiet, clap, whistle, empty, approach) gets that scene;
   * any other label gets the scene of its row (1st, 2nd, 3rd ...). */
  const REC = { idx: 0, label: '', until: 0 };
  document.addEventListener('click', (e) => {
    const b = e.target.closest && e.target.closest('#aiLabels [data-rec], #aiLabels [data-rec10]');
    if (!b) return;
    const row = b.closest('.ailab'), name = row && row.querySelector('b');
    REC.idx = Number(b.dataset.rec !== undefined ? b.dataset.rec : b.dataset.rec10) || 0;
    REC.label = name ? name.textContent.trim().toLowerCase() : '';
    REC.until = now() + (b.dataset.rec10 !== undefined ? 32 : 5);
  }, true);
  const captureScene = (src) => {
    if (now() > REC.until) return aiScene(src);
    const names = AI_AUTO[src];
    return names.includes(REC.label) ? REC.label : names[REC.idx % names.length];
  };

  function aiWindow(src, label) {          /* synthetic window in the board's capture format */
    const tau = 2 * Math.PI;
    if (src === 'motion') {
      const f = label === 'wave' ? uni(1.5, 2.5) : uni(4, 5), ph = uni(0, 6), out = new Float32Array(600);
      for (let i = 0; i < 100; i++) {
        const t = i / 50, v = [0, 0, 0, 0, 0, 0].map(() => gauss(0.05));
        v[2] += 9.81;
        if (label === 'wave') { v[1] += 6 * Math.sin(tau * f * t + ph); v[5] += 120 * Math.cos(tau * f * t); }
        else if (label === 'shake') { v[0] += 10 * Math.sin(tau * f * t + ph); v[3] += 200 * Math.sin(tau * f * t); }
        out.set(v, i * 6);
      }
      return out.buffer;
    }
    if (src === 'sound') {
      const s = new Float32Array(16000).map(() => gauss(200));
      if (label === 'whistle') {
        const f0 = uni(2500, 3000);
        for (let i = 0; i < 16000; i++) { const t = i / 16000; s[i] += 5000 * Math.sin(tau * (f0 * t + 400 * t * t)); }
      } else if (label === 'clap') {
        const i0 = 500 + Math.floor(Math.random() * 13500);
        for (let j = 0; j < 800; j++) s[i0 + j] += gauss(9000) * Math.exp(-j / 150);
      }
      return Int16Array.from(s, (v) => Math.max(-32768, Math.min(32767, Math.trunc(v)))).buffer;
    }
    const out = new Float32Array(640);
    for (let t = 0; t < 20; t++) {
      const row = []; for (let b = 0; b < 32; b++) row.push(50 + 400 * Math.exp(-b / 6) + gauss(3));
      if (label === 'approach') row[Math.max(24 - t, 0)] += 300;
      else if (label === 'wave') for (const b of [6, 7, 8]) row[b] += 200 * (1 + Math.sin(tau * 3 * t / 20));
      out.set(row.map((v) => Math.max(v, 0)), t * 32);
    }
    return out.buffer;
  }

  const AI_LIVE = {};
  function aiState() {
    const out = { alive: true };
    for (const src of ['motion', 'sound', 'radar']) {
      const m = AI_MODELS[src];
      if (!m) { out[src] = { loaded: false, data: true }; AI_LIVE[src] = null; continue; }
      let prob;
      try {
        const p = window.CuAI.predict(m, window.CuAI.features(src, aiWindow(src, aiScene(src))));
        prob = Array.from(p, (v) => Math.round(100 * v));
      } catch (e) { prob = m.labels.map((_, i) => (i === 0 ? 100 : 0)); }
      let top = 0; prob.forEach((v, i) => { if (v > prob[top]) top = i; });
      const thr = Math.round(100 * m.threshold);
      AI_LIVE[src] = prob[top] >= thr ? { label: m.labels[top], score: prob[top] } : null;
      out[src] = { loaded: true, data: true, model: m.name, threshold: thr, labels: m.labels, prob,
                   top: prob[top] >= thr ? top : -1, score: prob[top], runs: Math.floor(now()) % 100000,
                   infer_us: { motion: 310, sound: 2900, radar: 640 }[src] };
    }
    return out;
  }

  /* ------------------------------------------------------------ Modbus: an XY-MD02 at 1, a meter at 7 */
  const MB = { port: { en: false, baud: 9600, parity: 'N', stop: 1, tmo: 300, mqttw: false },
               points: [], vals: {}, log: [], stats: { tx: 0, ok: 0, timeout: 0, crc: 0, exception: 0, other: 0 },
               scan: { running: false, from: 0, to: 0, at: 0, found: [] }, hold1: { 0x101: 1, 0x102: 0 }, hold7: {} };
  for (let i = 0; i < 10; i++) MB.hold7[i] = i * 100;
  const MB_ERR = { 1: 'exception 1: illegal function', 2: 'exception 2: illegal data address', '-1': 'no answer (timeout)' };
  const hex = (b) => Array.from(b, (x) => x.toString(16).toUpperCase().padStart(2, '0')).join(' ');

  function crc(b) {
    let c = 0xFFFF;
    for (const x of b) { c ^= x; for (let i = 0; i < 8; i++) c = (c & 1) ? (c >> 1) ^ 0xA001 : c >> 1; }
    return b.concat([c & 255, c >> 8]);
  }
  function slaveAnswer(slave, fc, addr, n) {
    const t = now();
    if (slave === 1) {
      if (fc === 4 && addr >= 1 && addr + n <= 3) {
        const regs = [0, Math.round((27.3 + 0.4 * Math.sin(t / 30)) * 10), Math.round((61 + 3 * Math.sin(t / 50)) * 10)];
        return [regs.slice(addr, addr + n), null];
      }
      if (fc === 3 && addr >= 0x101 && addr + n <= 0x103) {
        const r = []; for (let a = addr; a < addr + n; a++) r.push(MB.hold1[a] || 0); return [r, null];
      }
      return [[], [3, 4, 6].includes(fc) ? 2 : 1];
    }
    if (slave === 7) {
      if (fc === 3 && addr + n <= 12) {
        const h = Object.assign({}, MB.hold7, { 10: 0x4060, 11: 0 }), r = [];
        for (let a = addr; a < addr + n; a++) r.push(h[a] || 0);
        return [r, null];
      }
      return [[], 2];
    }
    return [[], -1];
  }
  function xfer(slave, fc, addr, n, values) {
    values = values || [];
    let tx;
    if ([1, 2, 3, 4].includes(fc)) tx = crc([slave, fc, addr >> 8, addr & 255, n >> 8, n & 255]);
    else if (fc === 5 || fc === 6) {
      const v = fc === 6 ? values[0] & 0xFFFF : (values[0] ? 0xFF00 : 0);
      tx = crc([slave, fc, addr >> 8, addr & 255, v >> 8, v & 255]);
    } else {
      const body = [slave, 16, addr >> 8, addr & 255, 0, values.length, 2 * values.length];
      values.forEach((v) => body.push((v >> 8) & 255, v & 255));
      tx = crc(body);
    }
    MB.stats.tx++; MB.log.push([now(), 'T', tx]);
    let regs = [], exc = null, rx = [];
    if ([5, 6, 16].includes(fc)) {
      const tgt = (slave === 0 || slave === 1) ? MB.hold1 : MB.hold7;
      values.forEach((v, i) => { tgt[addr + i] = v & 0xFFFF; });
      if (slave === 0) return [tx, [], [], 0];
      if (slave !== 1 && slave !== 7) exc = -1;
      if (exc === null) rx = crc(fc !== 16 ? tx.slice(0, 6) : [slave, 16, addr >> 8, addr & 255, 0, values.length]);
    } else {
      [regs, exc] = slaveAnswer(slave, fc, addr, n);
      if (exc === null) { const d = []; regs.forEach((r) => d.push((r >> 8) & 255, r & 255)); rx = crc([slave, fc, d.length].concat(d)); }
      else if (exc !== -1) rx = crc([slave, fc | 0x80, exc]);
    }
    if (rx.length) MB.log.push([now(), 'R', rx]);
    MB.log = MB.log.slice(-16);
    const err = exc === null ? 0 : exc;
    MB.stats[err === 0 ? 'ok' : (err === -1 ? 'timeout' : 'exception')]++;
    return [tx, rx, regs, err];
  }
  function decode(p, regs) {
    const swap = p.type.endsWith('sw'), ty = p.type.replace('sw', '');
    if (ty === 'u16' || ty === 'bit') return regs[0];
    if (ty === 's16') return regs[0] > 32767 ? regs[0] - 65536 : regs[0];
    const hi = swap ? regs[1] : regs[0], lo = swap ? regs[0] : regs[1];
    const dv = new DataView(new ArrayBuffer(4)); dv.setUint16(0, hi); dv.setUint16(2, lo);
    if (ty === 'f32') return dv.getFloat32(0);
    if (ty === 's32') return dv.getInt32(0);
    return dv.getUint32(0);
  }
  function mbPoll() {
    if (!MB.port.en) return;
    for (const p of MB.points) {
      const v = MB.vals[p.name] || (MB.vals[p.name] = { next: 0, polls: 0, fails: 0 });
      if (now() < v.next) continue;
      v.next = now() + p.every;
      const cnt = ['u16', 's16', 'bit'].includes(p.type) ? 1 : 2;
      const [, , regs, err] = xfer(p.slave, p.fc, p.addr, cnt);
      v.polls++;
      if (err === 0 && regs.length) Object.assign(v, { ok: true, value: Math.round(decode(p, regs) * p.scale * 1000) / 1000, t: now(), error: '' });
      else { v.ok = false; v.error = MB_ERR[err] || 'error'; v.fails++; }
    }
  }
  function mbJson() {
    mbPoll();
    const sc = MB.scan;
    if (sc.running) {
      for (let s = sc.at; s <= sc.to; s++) {
        const err = xfer(s, sc.fc, sc.addr, 1)[3];
        if (err !== -1) sc.found.push({ slave: s, answer: err === 0 ? 'ok' : (MB_ERR[err] || 'exception') });
      }
      sc.at = sc.to; sc.running = false;
    }
    const t = now(), port = MB.port;
    const points = MB.points.map((p) => {
      const v = MB.vals[p.name] || {};
      const fresh = port.en && v.t && t - v.t < 3 * p.every + 5;
      return Object.assign({}, p, { value: fresh ? v.value : null, ok: !!v.ok, error: v.error || '',
        age_s: v.t ? Math.floor(t - v.t) : null, polls: v.polls || 0, fails: v.fails || 0 });
    });
    return Object.assign({}, port, { open: port.en, actual: port.en ? port.baud : 0,
      status: port.en ? `open ${port.baud} ${port.parity}8${port.stop} (real ${port.baud} baud)` : 'off',
      echo: port.en ? true : null, stats: MB.stats, points, scan: sc,
      log: MB.log.map(([tt, d, b]) => ({ ago_ms: Math.floor((t - tt) * 1000), dir: d, n: b.length, hex: hex(b) })) });
  }
  const num = (s, d) => { if (s === undefined || s === null || s === '') s = d; const v = Number(s); if (!Number.isInteger(v)) throw new Error('numbers please'); return v; };
  function mbRequest(q, writeOnly) {
    let slave, fc, addr;
    try { slave = num(q.slave, '-1'); fc = num(q.fc, writeOnly ? '6' : '3'); addr = num(q.addr, '-1'); }
    catch (e) { return [400, { ok: false, error: 'numbers please' }]; }
    if (slave < 0 || slave > 247 || ![1, 2, 3, 4, 5, 6, 16].includes(fc) || addr < 0 || addr > 65535 || (writeOnly && ![5, 6, 16].includes(fc)))
      return [400, { ok: false, error: 'slave 0..247, fc 1 2 3 4 5 6 16, addr 0..65535' }];
    if (!MB.port.en) return [503, { ok: false, error: 'Modbus is off: enable it first' }];
    let r;
    if (fc === 5 || fc === 6) r = xfer(slave, fc, addr, 1, [Number(q.value || 0)]);
    else if (fc === 16) r = xfer(slave, fc, addr, 0, (q.values || '').split(',').filter((x) => x.trim()).map(Number));
    else r = xfer(slave, fc, addr, Number(q.count || 1));
    const [tx, rx, regs, err] = r;
    return [200, { ok: err === 0, error: err === 0 ? '' : (MB_ERR[err] || 'error'), tx: hex(tx), rx: hex(rx), values: regs }];
  }

  /* ------------------------------------------------------------ rules */
  function localTime() { return new Date(Date.now() + STATE.tz * 60000); }
  function varNow(t) {
    const lt = localTime(), mb = {};
    for (let i = 0; i < 8; i++) { const p = MB.points[i]; mb['mb' + (i + 1)] = p ? ((MB.vals[p.name] || {}).value || 0) : 0; }
    const ai = (s) => AI_LIVE[s] || { label: '', score: 0 };
    return Object.assign({
      temp_c: 27.3 + 0.3 * Math.sin(t / 5), humidity_pct: 63.0, pressure_hpa: 1008.42,
      heading_deg: (t * 20) % 360, pitch_deg: 20 * Math.sin(t / 2), roll_deg: 15 * Math.cos(t / 3),
      accel_g: 1.0, pot1: 50 + 49 * Math.sin(t), pot2: 50, pot3: 50, pot4: 50,
      sw5: Math.floor(t) % 4 === 0 ? 1 : 0, sw6: 0, cap_btn0: Math.floor(t) % 3 === 0 ? 1 : 0, cap_btn1: 0,
      cap_slider: Math.floor(50 + 50 * Math.sin(t)), radar_presence: Math.sin(t) > 0 ? 1 : 0,
      radar_motion: 20000 + 15000 * Math.sin(t), sound_dbfs: -45 + 15 * Math.sin(t * 2),
      vision_top: STATE.vis ? 'sports ball' : '', vision_score: STATE.vis ? 87 : 0, vision_objects: STATE.vis ? 1 : 0,
      rssi_dbm: -52, ai_motion: ai('motion').label, ai_motion_score: ai('motion').score,
      ai_sound: ai('sound').label, ai_sound_score: ai('sound').score, ai_radar: ai('radar').label, ai_radar_score: ai('radar').score,
      mqtt_connected: STATE.mqtt.enable ? 1 : 0, hour: lt.getUTCHours(), minute: lt.getUTCMinutes(),
      weekday: lt.getUTCDay(), uptime_s: Math.floor(t),
    }, mb);
  }
  const fmt = (v) => { if (typeof v === 'string') return v; const r = Math.round(v * 10) / 10; return String(r); };
  function formGet(line, k) {
    for (const part of line.split('&')) {
      const i = part.indexOf('=');
      if (i >= 0) { if (part.slice(0, i) === k) return decodeURIComponent(part.slice(i + 1).replace(/\+/g, ' ')); }
      else if (part === k) return '';
    }
    return null;
  }
  const isNum = (s) => s.trim() !== '' && !isNaN(Number(s));
  function parseRules(text) {               /* mirror of rules_set()/parse_line() in rules.c */
    const rules = [], lines = text.split('\n');
    for (let no = 1; no <= lines.length; no++) {
      const line = lines[no - 1].replace(/\r$/, '');
      if (!line || line.startsWith('#')) continue;
      if (line.length >= 512) return [null, `line ${no} too long`];
      if (rules.length >= 16) return [null, 'at most 16 rules'];
      const g = (k) => { try { return formGet(line, k); } catch (e) { return null; } };
      const r = { name: (g('name') || 'rule').slice(0, 23), en: g('en') !== '0' };
      if (g('if') === null) return [null, `line ${no}: missing if=`];
      if (!VAR_NAMES.includes(g('if'))) return [null, `line ${no}: unknown variable`];
      r.if = g('if');
      if (g('op') === null) return [null, `line ${no}: missing op=`];
      if (!OPS.includes(g('op'))) return [null, `line ${no}: op must be gt lt ge le eq ne`];
      r.op = g('op');
      if (g('v') === null) return [null, `line ${no}: missing v=`];
      r.v = g('v').slice(0, 23);
      const kind = VARS[VAR_NAMES.indexOf(r.if)][3];
      if (kind === 'text') { if (!['eq', 'ne'].includes(r.op)) return [null, `line ${no}: text compares with eq or ne only`]; }
      else if (!isNum(r.v)) return [null, `line ${no}: v must be a number`];
      r.if2 = r.op2 = r.v2 = '';
      if (g('if2')) {
        if (!VAR_NAMES.includes(g('if2'))) return [null, `line ${no}: unknown variable`];
        if (g('op2') === null) return [null, `line ${no}: missing op2=`];
        if (!OPS.includes(g('op2'))) return [null, `line ${no}: op must be gt lt ge le eq ne`];
        if (g('v2') === null) return [null, `line ${no}: missing v2=`];
        const k2 = VARS[VAR_NAMES.indexOf(g('if2'))][3];
        if (k2 === 'text' && !['eq', 'ne'].includes(g('op2'))) return [null, `line ${no}: text compares with eq or ne only`];
        if (k2 !== 'text' && !isNum(g('v2'))) return [null, `line ${no}: v must be a number`];
        r.if2 = g('if2'); r.op2 = g('op2'); r.v2 = g('v2').slice(0, 23);
      }
      r.hold = parseInt(g('hold') || '0', 10) || 0; r.cool = parseInt(g('cool') || '0', 10) || 0;
      for (const k of ['a1', 'a2', 'e1']) {
        const a = g(k) || '';
        if (a && !ACTIONS.includes(a)) return [null, `line ${no}: unknown action`];
        r[k] = a; r[k + 'x'] = a ? (g(k + 'x') || '').slice(0, 79) : '';
      }
      if (!(r.a1 || r.a2 || r.e1)) return [null, `line ${no}: no action`];
      rules.push(r);
    }
    return [rules, null];
  }
  function rulesJson(t) {
    const [rules] = parseRules(STATE.rules_text), vals = varNow(t), live = STATE.rules_live;
    const test = (v, op, val) => {
      const x = vals[v], kind = VARS[VAR_NAMES.indexOf(v)][3];
      if (kind === 'text') return (x === val) === (op === 'eq');
      const y = Number(val);
      return { gt: x > y, lt: x < y, ge: x >= y, le: x <= y, eq: Math.abs(x - y) < 1e-4, ne: Math.abs(x - y) >= 1e-4 }[op];
    };
    const out = (rules || []).map((r, i) => {
      const c = test(r.if, r.op, r.v) && (!r.if2 || test(r.if2, r.op2, r.v2)) && r.en;
      const st = live[r.name + i] || (live[r.name + i] = { cond: false, fires: 0, last: null });
      if (c && !st.cond) { st.fires++; st.last = t; }
      st.cond = c;
      return Object.assign({}, r, { cond: c, active: c, fires: st.fires, ago_s: st.last !== null ? Math.floor(t - st.last) : -1 });
    });
    return { max: 16, rules: out, actions: ACTIONS,
      vars: VARS.map(([n, l, u, k]) => ({ n, u, k, now: fmt(vals[n]),
        l: n.startsWith('mb') && Number(n.slice(2)) <= MB.points.length ? 'Modbus: ' + MB.points[Number(n.slice(2)) - 1].name : l })) };
  }

  /* ------------------------------------------------------------ vision */
  function localIso() {
    const tz = STATE.tz, d = localTime(), p = (n) => String(n).padStart(2, '0');
    return `${d.getUTCFullYear()}-${p(d.getUTCMonth() + 1)}-${p(d.getUTCDate())}T${p(d.getUTCHours())}:${p(d.getUTCMinutes())}:${p(d.getUTCSeconds())}` +
      `${tz < 0 ? '-' : '+'}${p(Math.floor(Math.abs(tz) / 60))}:${p(Math.abs(tz) % 60)}`;
  }
  function visBox(t) {                      /* a ball moving around a synthetic 320x240 scene */
    const cx = 160 + 90 * Math.sin(t / 2), cy = 120 + 50 * Math.cos(t / 3);
    return [Math.trunc(cx - 40), Math.trunc(cy - 40), Math.trunc(cx + 40), Math.trunc(cy + 40)];
  }
  function visFrame(t) {                    /* 160x120 RGB565 little-endian */
    const [x0, y0, x1, y1] = visBox(t).map((v) => Math.floor(v / 2)), out = new Uint16Array(160 * 120);
    const mx = (x0 + x1) / 2, my = (y0 + y1) / 2;
    for (let y = 0; y < 120; y++) for (let x = 0; x < 160; x++) {
      let r = 20 + Math.floor(x / 3), g = 40 + Math.floor(y / 2), b = 90;
      if (x >= x0 && x < x1 && y >= y0 && y < y1 && (x - mx) ** 2 + (y - my) ** 2 < 400) { r = 240; g = 136; b = 62; }
      out[y * 160 + x] = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);
    }
    return out.buffer;
  }

  /* ------------------------------------------------------------ router */
  const json = (o, status) => new Response(JSON.stringify(o), { status: status || 200, headers: { 'Content-Type': 'application/json' } });
  const bin = (buf) => new Response(buf, { status: 200, headers: { 'Content-Type': 'application/octet-stream' } });
  const params = (s) => { const o = {}; new URLSearchParams(s).forEach((v, k) => { o[k] = v; }); return o; };

  async function bodyOf(init) {
    const b = init && init.body;
    if (b === undefined || b === null) return { text: '', bytes: null };
    if (typeof b === 'string') return { text: b, bytes: null };
    if (b instanceof URLSearchParams) return { text: b.toString(), bytes: null };
    if (b instanceof ArrayBuffer) return { text: '', bytes: b };
    if (ArrayBuffer.isView(b)) return { text: '', bytes: b.buffer.slice(b.byteOffset, b.byteOffset + b.byteLength) };
    if (b instanceof Blob) return { text: '', bytes: await b.arrayBuffer() };
    return { text: String(b), bytes: null };
  }

  async function route(url, init) {
    const method = ((init && init.method) || 'GET').toUpperCase(), p = url.pathname, q = params(url.search);
    const { text: body, bytes } = await bodyOf(init);
    const t = now() - T0;

    if (p === '/api/ai/capture') {
      if (!AI_AUTO[q.src]) return json({ ok: false, error: 'src=motion|sound|radar' }, 400);
      await sleep(q.src === 'motion' ? 2000 : 1000);
      return bin(aiWindow(q.src, captureScene(q.src)));
    }
    if (p === '/api/ai/model') {
      try {
        if (!AI_AUTO[q.src]) throw new Error('src=motion|sound|radar');
        const m = window.CuAI.fromCAI1(bytes || new ArrayBuffer(0));
        if (m.src !== q.src) throw new Error('model is for another sensor');
        AI_MODELS[q.src] = m; STATE.files['ai_' + q.src + '.cai'] = bytes.byteLength; STATE.writes++;
        return json({ ok: true });
      } catch (e) { return json({ ok: false, error: e.message || 'bad model' }, 400); }
    }
    if (p === '/api/modbus/points') {
      if (method === 'POST') {
        const pts = [];
        for (const ln of body.split('\n')) {
          if (!ln.trim() || ln.startsWith('#')) continue;
          const d = params(ln);
          if (!d.name || d.slave === undefined || d.addr === undefined) return json({ ok: false, error: `line ${pts.length + 1}: missing name, slave or addr` }, 400);
          pts.push({ name: d.name.slice(0, 15), slave: Number(d.slave), fc: Number(d.fc || 3), addr: Number(d.addr),
                     type: d.type || 'u16', scale: Number(d.scale || 1), unit: d.unit || '', every: Number(d.every || 2) });
        }
        MB.points = pts.slice(0, 16); MB.vals = {}; STATE.files['mbpts.cfg'] = body.length; STATE.writes++;
        return json({ ok: true });
      }
      return new Response(MB.points.map((x) => new URLSearchParams(x).toString()).join('\n'), { headers: { 'Content-Type': 'text/plain' } });
    }
    if (p === '/api/rules') {
      if (method === 'POST') {
        const [, why] = parseRules(body);
        if (why) return json({ ok: false, error: why }, 400);
        STATE.rules_text = body; STATE.rules_live = {}; STATE.files['rules.cfg'] = new TextEncoder().encode(body).length; STATE.writes++;
        return json({ ok: true });
      }
      return json(rulesJson(t));
    }
    if (body) Object.assign(q, params(body));

    if (p === '/api/state') {
      return json({ up: Math.floor(t), cm33: { valid: 63, n: Math.floor(t * 20),
        acc: [Math.sin(t) * 2, Math.cos(t * 1.3) * 1.5, 9.7 + 0.2 * Math.sin(t * 3)], gyr: [10 * Math.sin(t * 2), -5.2, 1.1], imu_t: 31.2,
        pitch: 20 * Math.sin(t / 2), roll: 15 * Math.cos(t / 3), mag: [22.1, -8.3, 40.2], head: (t * 20) % 360, cal: t > 8 ? 1 : 0,
        p: 1008.42, bt: 30.1, alt: 40.5, t: 27.3 + 0.3 * Math.sin(t / 5), rh: 63.0,
        pots: [0, 1, 2, 3].map((i) => Math.floor(2047 + 2000 * Math.sin(t + i))), sw5: Math.floor(t) % 4 === 0, sw6: 0,
        led: STATE.led, heap: 120000, heap_min: 98000 },
        cm55: { ready: 1, hb: Math.floor(t * 20), valid: 63, b0: Math.floor(t) % 3 === 0, b1: 0, slider: Math.floor(50 + 50 * Math.sin(t)),
          slider_t: 1, proto: 14, sw: 5, r_energy: 2.1e6, r_motion: 20000 + 15000 * Math.sin(t), r_pres: Math.sin(t) > 0 ? 1 : 0,
          r_frames: Math.floor(t * 200), mic: -45 + 15 * Math.sin(t * 2), mic_pk: -20, touch: 0, tx: 0, ty: 0,
          page: STATE.page, rgb_mode: STATE.rgb_mode, fps: 31 },
        time: localIso(),
        net: { state: 'connected', ssid: 'CUEE-Lab', ip: '192.168.1.57', rssi: -52, ch: 6, ap: 0, ap_ssid: 'CUEE-E84-1A2B', ap_ip: '',
               clients: 0, mac: '00:A0:50:12:1A:2B', err: '', req: Math.floor(t * 5) },
        mqtt: { state: STATE.mqtt.enable ? 'connected' : 'off', host: STATE.mqtt.host, base: 'cuee/e84-121a2b',
                tx: Math.floor(t / 5) + 21, rx: 3 } });
    }
    if (p === '/api/mqtt' && method === 'POST') {
      const m = STATE.mqtt;
      for (const k of ['host', 'user', 'id', 'base']) if (k in q) m[k] = q[k];
      for (const k of ['port', 'tls', 'interval']) if (k in q) m[k] = Number(q[k]);
      for (const k of ['enable', 'ha', 'cmd']) if (k in q) m[k] = q[k] === '1';
      if ('pass' in q) m.has_pass = q.pass !== '';
      STATE.files['mqtt.cfg'] = 142; STATE.writes++;
      return json({ ok: true });
    }
    if (p === '/api/mqtt') {
      const m = STATE.mqtt, on = m.enable;
      return json(Object.assign({}, m, { state: on ? 'connected' : 'off', err: '', client_id: 'cuee-e84-121a2b', topic: 'cuee/e84-121a2b',
        tx: on ? Math.floor(t / 5) + 21 : 0, rx: on ? 3 : 0, connects: on ? 1 : 0, since_s: on ? Math.floor(t) : 0 }));
    }
    if (p === '/api/mqtt/ca') { STATE.mqtt.custom_ca = !('clear' in q); return json({ ok: true }); }
    if (p === '/api/modbus' && method === 'POST') {
      const port = MB.port;
      port.en = (q.en !== undefined ? q.en : (port.en ? '1' : '0')) === '1';
      port.baud = Number(q.baud || port.baud); port.parity = q.parity || port.parity;
      port.stop = Number(q.stop || port.stop); port.tmo = Number(q.tmo || port.tmo);
      port.mqttw = (q.mqttw !== undefined ? q.mqttw : (port.mqttw ? '1' : '0')) === '1';
      STATE.files['modbus.cfg'] = 60; STATE.writes++;
      return json({ ok: true });
    }
    if (p === '/api/modbus') return json(mbJson());
    if (p === '/api/modbus/request' || p === '/api/modbus/write') { const [code, j] = mbRequest(q, p.endsWith('write')); return json(j, code); }
    if (p === '/api/modbus/scan') {
      MB.scan = { running: true, from: Number(q.from || 1), to: Number(q.to || 10), fc: Number(q.fc || 3), addr: Number(q.addr || 0),
                  at: Number(q.from || 1), found: [] };
      return json({ ok: true });
    }
    if (p === '/api/ai') return json(aiState());
    if (p === '/api/ai/unload') { delete AI_MODELS[q.src]; delete STATE.files['ai_' + q.src + '.cai']; return json({ ok: true }); }
    if (p === '/api/time' && method === 'POST') {
      const tz = Number(q.tz !== undefined ? q.tz : STATE.tz);
      if (!(tz >= -720 && tz <= 840)) return json({ ok: false, error: 'tz -720..840 minutes' }, 400);
      STATE.tz = tz; STATE.server = q.server || STATE.server; STATE.files['time.cfg'] = 30; STATE.writes++;
      return json({ ok: true });
    }
    if (p === '/api/time') return json({ synced: true, epoch: Math.floor(now()), local: localIso(), tz: STATE.tz, server: STATE.server, last_sync_s: Math.floor(t) % 3600 });
    if (p === '/api/storage') {
      return json({ ready: true, status: 'mounted, 208 blocks of 256 KB', total_kb: 53248, used_kb: 1536 + 4 * Object.keys(STATE.files).length,
        writes: STATE.writes, errors: 0, pending: 0, guard_parks: STATE.writes * 2,
        files: Object.keys(STATE.files).sort().map((k) => ({ name: k, size: STATE.files[k] })) });
    }
    if (p === '/api/storage/format' || p === '/api/settings/reset') {
      if (q.confirm !== 'yes') return json({ ok: false, error: 'send confirm=yes' }, 400);
      STATE.files = {}; STATE.rules_text = ''; STATE.rules_live = {};
      return json({ ok: true });
    }
    if (p === '/api/wifi/forget') { delete STATE.files['wifi.cfg']; return json({ ok: true }); }
    if (p === '/api/info') return json({ name: 'AIoT PSoC Edge E84 by NKR ESID CUEE', version: window.CUEE_DEMO_VERSION || '1.5.0',
      built: 'online demo — simulated board', cores: 'CM33_S boot | CM33_NS sensors+Wi-Fi+web+MQTT | CM55 LCD+radar+mic+camera+NPU' });
    if (p === '/api/led') { const i = Number(q.i || 0); if ('toggle' in q) STATE.led[i] ^= 1; else if ('on' in q) STATE.led[i] = q.on === '1' ? 1 : 0; return json({ ok: true }); }
    if (p === '/api/rgb') { if ('mode' in q) STATE.rgb_mode = Number(q.mode); return json({ ok: true }); }
    if (p === '/api/lcd') { if ('page' in q) STATE.page = Number(q.page); return json({ ok: true }); }
    if (p === '/api/vision' && method === 'POST') {
      if ('enable' in q) STATE.vis = Number(q.enable);
      if ('mode' in q) STATE.vmode = (q.mode === 'detect' || q.mode === '1') ? 'detect' : 'classify';
      if ('conf' in q) STATE.conf = Number(q.conf);
      if ('opts' in q) STATE.opts = Number(q.opts);
      return json({ ok: true });
    }
    if (p === '/api/vision') {
      const on = STATE.vis, det = STATE.vmode === 'detect';
      return json({ state: on ? 'running' : 'off', mode: STATE.vmode, conf: STATE.conf, opts: STATE.opts,
        model: on ? (det ? 'yolov8n' : 'yolov8n-cls') : '', cls_model: 'yolov8n-cls', det_model: 'yolov8n',
        input: det ? [256, 192] : [160, 160], frames: Math.floor(t * 5), inferences: Math.floor(t * 5), result_id: Math.floor(t * 5),
        cam_fps: 5.0, fps: 5.0, npu_ms: det ? 62.0 : 17.9, pre_ms: 2.6, post_ms: 0.6, est_ms: det ? 29.7 : 16.6, arena: 412000,
        detail: on ? 'running' : 'stopped', frame_no: on ? Math.floor(t * 5) : 0, cam: [320, 240],
        det: on && det ? [{ label: 'sports ball', cls: 32, score: 87, box: visBox(t) }] : [],
        top: on && !det ? [{ label: 'orange', cls: 950, prob: 71 }, { label: 'tennis_ball', cls: 852, prob: 12 }, { label: 'lemon', cls: 951, prob: 6 }] : [] });
    }
    if (p === '/api/vision/frame') return bin(visFrame(t));
    if (p === '/api/wifi/scan') { STATE.scan_id++; return json({ ok: true }); }
    if (p === '/api/wifi/list') {
      return json({ busy: 0, id: STATE.scan_id, aps: [{ ssid: 'CUEE-Lab', rssi: -48, ch: 6, sec: 1 },
        { ssid: 'EE-Guest', rssi: -67, ch: 11, sec: 0 }, { ssid: 'TrueMove_5G', rssi: -80, ch: 1, sec: 1 }] });
    }
    return json({ ok: true });
  }

  const realFetch = window.fetch.bind(window);
  window.fetch = function (input, init) {
    const raw = typeof input === 'string' ? input : (input && input.url) || '';
    const url = new URL(raw, window.location.href);
    if (url.pathname.startsWith('/api/') || url.pathname.indexOf('/api/') >= 0 && url.origin === window.location.origin) {
      const apiPath = url.pathname.slice(url.pathname.indexOf('/api/'));
      const u = new URL(apiPath + url.search, 'http://board.local');
      return route(u, init || (typeof input === 'object' ? { method: input.method } : undefined))
        .catch((e) => json({ ok: false, error: String(e && e.message || e) }, 500));
    }
    return realFetch(input, init);
  };
})();
