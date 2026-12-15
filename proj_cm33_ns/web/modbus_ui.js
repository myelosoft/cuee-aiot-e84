/* modbus_ui.js — the Modbus RTU card of the dashboard
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 */
(function () {
  'use strict';
  const $ = (id) => document.getElementById(id);
  const FC = { 1: '01 read coils', 2: '02 read discrete inputs', 3: '03 read holding registers', 4: '04 read input registers',
               5: '05 write coil', 6: '06 write register', 16: '16 write registers' };
  const TYPES = ['u16', 's16', 'u32', 's32', 'f32', 'u32sw', 's32sw', 'f32sw'];
  let pts = [], editing = -1, last = null, busy = false;

  const enc = (o) => Object.entries(o).map(([k, v]) => k + '=' + encodeURIComponent(v)).join('&');
  const line = (p) => enc({ name: p.name, slave: p.slave, fc: p.fc, addr: p.addr, type: p.fc <= 2 ? 'bit' : p.type, scale: p.scale, unit: p.unit || '', every: p.every });

  async function savePoints(list) {
    try {
      const r = await fetch('/api/modbus/points', { method: 'POST', headers: { 'Content-Type': 'text/plain' }, body: list.map(line).join('\n') + '\n' });
      const j = await r.json();
      if (!j.ok) { toast(j.error || 'refused'); return false; }
      pts = list; render(); return true;
    } catch (e) { toast('request failed'); return false; }
  }

  function render() {
    const d = last || {};
    $('mbDot').className = 'dot' + (d.open && d.echo !== false ? ' on' : '');
    $('mbState').textContent = d.en ? (d.open ? 'on' : 'not open') : 'off';
    $('mbStatus').textContent = d.status || '';
    $('mbEcho').textContent = d.echo === true ? 'echo ok (SW14 ON)' : d.echo === false ? 'no echo: slide SW14 ON / check the transceiver' : '';
    $('mbEcho').style.color = d.echo === false ? 'var(--warn)' : 'var(--mute)';
    const s = d.stats || {};
    $('mbStats').textContent = d.en ? `sent ${s.tx || 0} · answered ${s.ok || 0} · no answer ${s.timeout || 0} · CRC ${s.crc || 0} · exception ${s.exception || 0}` : '';
    const rows = (d.points || pts).map((p, i) => {
      const val = p.value === null || p.value === undefined ? '–' : p.value;
      const st = p.ok ? `<span style="color:var(--ok)">ok</span>` : (p.error ? `<span style="color:var(--warn)">${esc(p.error)}</span>` : '<span class="lbl">waiting</span>');
      return `<tr><td><b>${esc(p.name)}</b></td><td>${p.slave}</td><td>${p.fc}</td><td>${p.addr} <small class="lbl">0x${Number(p.addr).toString(16).padStart(4, '0')}</small></td>
        <td>${p.type}${Number(p.scale) !== 1 ? ' × ' + p.scale : ''}</td><td class="mbv">${val} <small>${esc(p.unit || '')}</small></td><td>${st}</td>
        <td><button class="btn chip" data-ed="${i}">edit</button><button class="btn chip" data-del="${i}">✕</button></td></tr>`;
    }).join('');
    $('mbRows').innerHTML = rows || '<tr><td colspan="8" class="lbl">No points yet — add one below or press “XY-MD02”.</td></tr>';
    const sc = d.scan || {};
    $('mbScanRes').innerHTML = sc.running ? `scanning slave ${sc.at} of ${sc.from}–${sc.to}…`
      : (sc.found && sc.found.length ? 'found: ' + sc.found.map((f) => `<b>${f.slave}</b> <small class="lbl">(${esc(f.answer)})</small>`).join(' · ') : (sc.to ? 'nobody answered' : ''));
    $('mbLog').innerHTML = (d.log || []).slice().reverse().map((e) =>
      `<div><small class="lbl">${(e.ago_ms / 1000).toFixed(1)} s</small> <b style="color:${e.dir === 'T' ? 'var(--acc)' : 'var(--ok)'}">${e.dir === 'T' ? '→' : '←'}</b> <code>${esc(e.hex)}</code></div>`).join('') || '<span class="lbl">no traffic yet</span>';
    if (!document.activeElement || !$('mbCard').contains(document.activeElement)) {
      $('mbEn').checked = !!d.en; $('mbBaud').value = d.baud || 9600; $('mbPar').value = d.parity || 'N';
      $('mbStop').value = d.stop || 1; $('mbTmo').value = d.tmo || 300; $('mbMqw').checked = !!d.mqttw;
    }
  }

  async function poll() {
    if (busy || document.hidden) return;
    try {
      last = await (await fetch('/api/modbus', { cache: 'no-store' })).json();
      if (editing < 0) pts = (last.points || []).map((p) => ({ name: p.name, slave: p.slave, fc: p.fc, addr: p.addr, type: p.type, scale: p.scale, unit: p.unit, every: p.every }));
      render();
    } catch (e) { /* offline */ }
  }

  function formPoint() {
    const fc = +$('mbPFc').value;
    return { name: $('mbPName').value.trim(), slave: +$('mbPSlave').value, fc, addr: $('mbPAddr').value.trim(),
             type: $('mbPType').value, scale: $('mbPScale').value.trim() || '1', unit: $('mbPUnit').value.trim(), every: +$('mbPEvery').value || 2 };
  }
  function fillPoint(p) {
    $('mbPName').value = p.name; $('mbPSlave').value = p.slave; $('mbPFc').value = p.fc; $('mbPAddr').value = p.addr;
    $('mbPType').value = TYPES.includes(p.type) ? p.type : 'u16'; $('mbPScale').value = p.scale; $('mbPUnit').value = p.unit || ''; $('mbPEvery').value = p.every;
  }

  document.addEventListener('DOMContentLoaded', () => {
    if (!$('mbCard')) return;
    $('mbPType').innerHTML = TYPES.map((t) => `<option>${t}</option>`).join('');
    $('mbRFc').innerHTML = Object.entries(FC).map(([k, v]) => `<option value="${k}">${v}</option>`).join('');
    $('mbRFc').value = '4';
    const rHint = () => { const fc = +$('mbRFc').value; $('mbRNLab').textContent = fc === 5 || fc === 6 ? 'value' : fc === 16 ? 'values (1,2,3)' : 'count'; };
    $('mbRFc').addEventListener('change', rHint); rHint();

    $('mbSave').addEventListener('click', async () => {
      const j = await post('/api/modbus', enc({ en: $('mbEn').checked ? 1 : 0, baud: $('mbBaud').value, parity: $('mbPar').value,
                                                 stop: $('mbStop').value, tmo: $('mbTmo').value, mqttw: $('mbMqw').checked ? 1 : 0 }));
      if (j && j.ok) toast($('mbEn').checked ? 'Modbus on' : 'Modbus off');
      setTimeout(poll, 400);
    });
    $('mbXy').addEventListener('click', async () => {
      const add = [{ name: 'temp', slave: 1, fc: 4, addr: 1, type: 's16', scale: '0.1', unit: '°C', every: 2 },
                   { name: 'humidity', slave: 1, fc: 4, addr: 2, type: 'u16', scale: '0.1', unit: '%', every: 2 }];
      if (pts.length + 2 > 16) { toast('16 points max'); return; }
      if (await savePoints(pts.concat(add))) toast('XY-MD02 added (slave 1, 9600 8N1)');
      if (!$('mbEn').checked) { $('mbEn').checked = true; $('mbBaud').value = 9600; $('mbPar').value = 'N'; $('mbStop').value = 1; $('mbSave').click(); }
    });
    $('mbAdd').addEventListener('click', async () => {
      const p = formPoint();
      if (!p.name) { toast('name?'); return; }
      if (new TextEncoder().encode(p.name).length > 15) { toast('name: 15 bytes max (about 5 Thai letters)'); return; }
      const list = pts.slice();
      if (editing >= 0) list[editing] = p; else list.push(p);
      if (await savePoints(list)) { editing = -1; $('mbAdd').textContent = 'Add point'; $('mbPName').value = ''; }
    });
    $('mbRows').addEventListener('click', async (e) => {
      const t = e.target;
      if (t.dataset.ed) { editing = +t.dataset.ed; fillPoint(pts[editing]); $('mbAdd').textContent = 'Save point'; }
      if (t.dataset.del && confirm('Delete point “' + pts[+t.dataset.del].name + '”?')) { const l = pts.slice(); l.splice(+t.dataset.del, 1); await savePoints(l); }
    });
    $('mbSend').addEventListener('click', async () => {
      const fc = +$('mbRFc').value, n = $('mbRN').value.trim();
      const q = { slave: $('mbRSlave').value, fc, addr: $('mbRAddr').value.trim() };
      if (fc === 5 || fc === 6) q.value = n; else if (fc === 16) q.values = n; else q.count = n || 1;
      busy = true; $('mbRes').innerHTML = '<span class="lbl">…</span>';
      try {
        const r = await fetch(fc >= 5 ? '/api/modbus/write' : '/api/modbus/request', { method: 'POST', headers: { 'Content-Type': 'application/x-www-form-urlencoded' }, body: enc(q) });
        const j = await r.json();
        const base = parseInt(q.addr) || 0;
        let h = `<div><span class="lbl">sent</span> <code>${esc(j.tx || '')}</code></div><div><span class="lbl">got</span> <code>${esc(j.rx || '—')}</code></div>`;
        h += `<div style="margin-top:4px;color:${j.ok ? 'var(--ok)' : 'var(--warn)'}">${j.ok ? 'ok' : esc(j.error || 'error')}</div>`;
        if (j.values && j.values.length) {
          h += '<table class="cm" style="margin-top:6px"><tr><th>address</th><th>value</th><th>hex</th><th>signed</th></tr>' + j.values.map((v, i) =>
            `<tr><td>${base + i} <small class="lbl">0x${(base + i).toString(16).padStart(4, '0')}</small></td><td>${v}</td><td>0x${v.toString(16).padStart(4, '0')}</td><td>${v > 32767 ? v - 65536 : v}</td></tr>`).join('') + '</table>';
        }
        $('mbRes').innerHTML = h;
      } catch (err) { $('mbRes').textContent = 'request failed'; }
      busy = false; poll();
    });
    $('mbScan').addEventListener('click', async () => {
      await post('/api/modbus/scan', enc({ from: $('mbSFrom').value, to: $('mbSTo').value, fc: $('mbSFc').value, addr: $('mbSAddr').value }));
      poll();
    });
    setInterval(poll, 2000); poll();
  });
})();
