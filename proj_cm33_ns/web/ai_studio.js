/* ai_studio.js — the AI Studio card of the dashboard (UI only; maths in ai_core.js)
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * Record windows from the board -> keep them in the browser (IndexedDB) ->
 * train a small network here -> upload the CAI1 file -> the board runs it.
 */
(function () {
  'use strict';
  const AI = window.CuAI, $ = (id) => document.getElementById(id);
  const HELP = {
    motion: 'Hold or move the board the same way for each label. A sample is 2 s of accelerometer + gyro (50 Hz).',
    sound: 'Make the sound near the board during the 1 s window. A sample is 1 s of microphone audio (16 kHz).',
    radar: 'Move in front of the radar (front of the base board, up to ~1.5 m). A sample is 1 s of range profiles.',
  };
  const EXAMPLES = { motion: ['idle', 'wave', 'shake'], sound: ['quiet', 'clap', 'whistle'], radar: ['empty', 'wave', 'approach'] };
  const S = { src: 'motion', data: {}, model: {}, report: {}, busy: false, stop: false, sel: -1, db: null, test: null };
  for (const k of AI.SRC_NAMES) S.data[k] = { labels: [], samples: [] };

  /* ---------- storage in the browser (IndexedDB, falls back to memory) ---------- */
  function dbOpen() {
    return new Promise((res) => {
      try {
        const r = indexedDB.open('cuee-ai', 1);
        r.onupgradeneeded = () => r.result.createObjectStore('ds');
        r.onsuccess = () => res(r.result);
        r.onerror = () => res(null);
      } catch (e) { res(null); }
    });
  }
  function dbSave(src) {
    if (!S.db) return;
    try { S.db.transaction('ds', 'readwrite').objectStore('ds').put(S.data[src], src); } catch (e) { /* memory only */ }
  }
  function dbLoad(src) {
    return new Promise((res) => {
      if (!S.db) { res(null); return; }
      try { const q = S.db.transaction('ds').objectStore('ds').get(src); q.onsuccess = () => res(q.result || null); q.onerror = () => res(null); }
      catch (e) { res(null); }
    });
  }

  /* ---------- talking to the board ---------- */
  async function capture(src) {
    const r = await fetch('/api/ai/capture?src=' + src, { method: 'POST' });
    if (!r.ok) { let m = 'HTTP ' + r.status; try { m = (await r.json()).error || m; } catch (e) { } throw new Error(m); }
    const buf = await r.arrayBuffer();
    if (buf.byteLength !== AI.SRC[src].raw) throw new Error('unexpected size ' + buf.byteLength);
    return buf;
  }

  /* ---------- drawing ---------- */
  function plot(raw, src) {
    const c = $('aiPlot'), w = c.width = c.clientWidth * (window.devicePixelRatio || 1), h = c.height = c.clientHeight * (window.devicePixelRatio || 1);
    const g = c.getContext('2d');
    g.clearRect(0, 0, w, h);
    if (!raw) return;
    const a = AI.rawToArray(src, raw);
    if (src === 'radar') {
      const T = 20, B = 32;
      let mx = 1e-9; for (const v of a) mx = Math.max(mx, v);
      for (let t = 0; t < T; t++) for (let b = 0; b < B; b++) {
        const v = Math.sqrt(a[t * B + b] / mx);
        g.fillStyle = 'rgb(' + Math.round(240 * v) + ',' + Math.round(136 * v) + ',' + Math.round(62 * v + 20) + ')';
        g.fillRect(t * w / T, h - (b + 1) * h / B, w / T + 1, h / B + 1);
      }
      g.fillStyle = '#8b949e'; g.font = (11 * (window.devicePixelRatio || 1)) + 'px system-ui';
      g.fillText('time →   (range ↑ near at the bottom)', 6, 14 * (window.devicePixelRatio || 1));
      return;
    }
    const lines = src === 'sound' ? [{ n: 1, off: 0, col: '#f0883e', sc: 1 / 32768 }]
      : [0, 1, 2, 3, 4, 5].map((k) => ({ n: 6, off: k, col: ['#ff7b72', '#7ee787', '#79c0ff', '#ff7b7288', '#7ee78788', '#79c0ff88'][k], sc: k < 3 ? 1 / 20 : 1 / 500 }));
    const N = a.length / lines[0].n;
    for (const L of lines) {
      g.strokeStyle = L.col; g.lineWidth = 1.2; g.beginPath();
      const step = Math.max(1, Math.floor(N / w));
      for (let i = 0; i < N; i += step) {
        let v = a[i * L.n + L.off] * L.sc;
        if (src === 'sound') { let m = 0; for (let j = i; j < Math.min(N, i + step); j++) m = Math.max(m, Math.abs(a[j])); v = m / 32768 * (i / step % 2 ? 1 : -1); }
        const x = i / N * w, y = h / 2 - Math.max(-1, Math.min(1, v)) * h * 0.45;
        i ? g.lineTo(x, y) : g.moveTo(x, y);
      }
      g.stroke();
    }
  }
  function play(raw) {
    try {
      const a = new Int16Array(raw), ctx = new (window.AudioContext || window.webkitAudioContext)();
      const b = ctx.createBuffer(1, a.length, 16000), d = b.getChannelData(0);
      for (let i = 0; i < a.length; i++) d[i] = a[i] / 32768;
      const s = ctx.createBufferSource(); s.buffer = b; s.connect(ctx.destination); s.start();
    } catch (e) { toast('cannot play here'); }
  }

  /* ---------- rendering ---------- */
  function render() {
    const d = S.data[S.src];
    document.querySelectorAll('#aiTabs .btn').forEach((b) => b.classList.toggle('on', b.dataset.src === S.src));
    $('aiHelp').textContent = HELP[S.src];
    $('aiPlay').style.display = S.src === 'sound' ? '' : 'none';
    $('aiLabels').innerHTML = d.labels.length ? d.labels.map((l, i) => {
      const n = d.samples.filter((s) => s.label === l).length;
      return `<div class="ailab"><b>${esc(l)}</b><span class="lbl">${n} sample${n === 1 ? '' : 's'}</span>
        <button class="btn chip" data-rec="${i}">● Record</button><button class="btn chip" data-rec10="${i}">× 10</button>
        <button class="btn chip" data-show="${i}">show</button><button class="btn chip" data-del="${i}">✕</button></div>`;
    }).join('') : `<div class="lbl" style="padding:6px 0">No labels yet. Add 2 or more, e.g. ${EXAMPLES[S.src].join(', ')} — or <a href="#" id="aiEx">use these</a>.</div>`;
    const total = d.samples.length, per = d.labels.map((l) => d.samples.filter((s) => s.label === l).length);
    $('aiCount').textContent = total ? `${total} samples · ${Math.round(total * AI.SRC[S.src].raw / 1024)} KB in this browser` : '';
    const ready = d.labels.length >= 2 && per.every((n) => n >= 3);
    $('aiTrain').disabled = S.busy || !ready;
    $('aiTrainHint').textContent = ready ? (per.some((n) => n < 10) ? 'tip: 10+ samples per label work much better' : '') : 'needs 2+ labels with 3+ samples each';
    const m = S.model[S.src];
    $('aiDeploy').disabled = S.busy || !m; $('aiDl').disabled = !m; $('aiTestBtn').disabled = S.busy || !m;
    if (!$('aiName').value && d.labels.length) $('aiName').value = S.src + ' ' + d.labels.slice(0, 3).join('/');
    const r = S.report[S.src];
    $('aiResult').innerHTML = r ? cmTable(r) : '';
    document.querySelectorAll('#aiLabels [data-rec]').forEach((b) => (b.disabled = S.busy));
    document.querySelectorAll('#aiLabels [data-rec10]').forEach((b) => (b.disabled = S.busy));
  }
  function cmTable(r) {
    const labs = S.model[S.src] ? S.model[S.src].labels : [];
    const pct = r.vacc != null ? r.vacc : r.acc;
    let h = `<div class="lbl" style="margin:6px 0">Accuracy on ${r.on === 'validation' ? r.val + ' held-back' : r.train + ' training'} samples: <b style="color:${pct > 0.85 ? 'var(--ok)' : pct > 0.6 ? 'var(--warn)' : 'var(--bad)'}">${Math.round(pct * 100)} %</b>
      · rows = true label, columns = what the model said</div><table class="cm"><tr><th></th>${labs.map((l) => `<th>${esc(l)}</th>`).join('')}</tr>`;
    r.confusion.forEach((row, i) => { h += `<tr><th>${esc(labs[i])}</th>${row.map((v, j) => `<td class="${v ? (i === j ? 'g' : 'b') : ''}">${v || ''}</td>`).join('')}</tr>`; });
    return h + '</table>';
  }
  function status(t, p) { $('aiStatus').textContent = t || ''; $('aiProg').style.width = ((p || 0) * 100) + '%'; }

  /* ---------- actions ---------- */
  async function record(li, times) {
    const d = S.data[S.src], lab = d.labels[li], src = S.src;
    S.busy = true; S.stop = false; render();
    $('aiStop').style.display = '';
    try {
      for (let k = 0; k < times && !S.stop; k++) {
        const secs = AI.SRC[src].ms / 1000;
        status(`“${lab}” ${times > 1 ? (k + 1) + '/' + times + ' ' : ''}— recording ${secs} s, ${src === 'sound' ? 'make the sound' : 'do it'} now…`, 0);
        const t0 = Date.now(), tick = setInterval(() => status($('aiStatus').textContent, Math.min(1, (Date.now() - t0) / AI.SRC[src].ms)), 100);
        let raw;
        try { raw = await capture(src); } finally { clearInterval(tick); }
        d.samples.push({ label: lab, t: Date.now(), raw });
        S.sel = d.samples.length - 1;
        plot(raw, src);
        dbSave(src); render();
        if (times > 1 && k + 1 < times) { status('get ready…', 0); await new Promise((r) => setTimeout(r, 700)); }
      }
      status('recorded', 1);
    } catch (e) { status('recording failed: ' + e.message, 0); toast(e.message); }
    S.busy = false; $('aiStop').style.display = 'none'; render();
  }
  async function train() {
    const d = S.data[S.src], src = S.src;
    const X = [], y = [];
    status('computing features…', 0);
    await new Promise((r) => setTimeout(r, 20));
    d.samples.forEach((s) => { const i = d.labels.indexOf(s.label); if (i >= 0) { X.push(AI.features(src, s.raw)); y.push(i); } });
    const hid = $('aiHidden').value.split(',').map(Number), ep = Math.max(5, Math.min(500, parseInt($('aiEpochs').value) || 60));
    S.busy = true; S.stop = false; render(); $('aiStop').style.display = '';
    const { model, report } = await AI.train(X, y, d.labels, {
      src, hidden: [hid[0], hid[1] || 0], epochs: ep, name: $('aiName').value.trim() || src, threshold: $('aiThr').value / 100,
      onEpoch: (e, r) => { status(`training: epoch ${e}/${ep} · loss ${r.loss.toFixed(3)} · accuracy ${Math.round(r.acc * 100)} %` + (r.vacc != null ? ` (held-back ${Math.round(r.vacc * 100)} %)` : ''), e / ep); return !S.stop; },
    });
    S.model[src] = model; S.report[src] = report;
    S.busy = false; $('aiStop').style.display = 'none';
    status(`trained ${report.epochs} epochs · ${Math.round(AI.toCAI1(model).byteLength / 1024)} KB model — test it or deploy it`, 1);
    render();
  }
  async function testOnce() {
    const src = S.src, m = S.model[src];
    S.busy = true; render();
    try {
      status('recording one window to test…', 0);
      const raw = await capture(src);
      plot(raw, src);
      const p = AI.predict(m, AI.features(src, raw));
      let b = 0; p.forEach((v, i) => { if (v > p[b]) b = i; });
      status(`browser model says: ${m.labels[b]} (${Math.round(p[b] * 100)} %) — ` + m.labels.map((l, i) => `${l} ${Math.round(p[i] * 100)}%`).join(' · '), 1);
    } catch (e) { status('test failed: ' + e.message, 0); }
    S.busy = false; render();
  }
  async function deploy() {
    const src = S.src, m = S.model[src];
    m.name = $('aiName').value.trim() || m.name; m.threshold = $('aiThr').value / 100;
    const buf = AI.toCAI1(m);
    status('sending ' + Math.round(buf.byteLength / 1024) + ' KB to the board…', 0.5);
    try {
      const r = await fetch('/api/ai/model?src=' + src, { method: 'POST', headers: { 'Content-Type': 'application/octet-stream' }, body: buf });
      const j = await r.json();
      if (!j.ok) throw new Error(j.error || 'refused');
      status('running on the board and saved to its flash ✓', 1); toast('model deployed');
    } catch (e) { status('deploy failed: ' + e.message, 0); toast(e.message); }
    pollLive();
  }
  function download(name, data, type) {
    const a = document.createElement('a');
    a.href = URL.createObjectURL(new Blob([data], { type }));
    a.download = name; document.body.appendChild(a); a.click(); a.remove();
    setTimeout(() => URL.revokeObjectURL(a.href), 2000);
  }

  /* ---------- live results from the board ---------- */
  let liveBusy = false;
  async function pollLive() {
    if (liveBusy || document.hidden) return;
    liveBusy = true;
    try {
      const j = await (await fetch('/api/ai', { cache: 'no-store' })).json();
      $('aiLive').innerHTML = AI.SRC_NAMES.map((s) => {
        const a = j[s] || {};
        if (!a.loaded) return `<div class="ailive"><b>${s}</b><span class="lbl">no model on the board</span></div>`;
        const top = a.top >= 0 ? a.labels[a.top] : '?';
        return `<div class="ailive"><b>${s}</b><span>${esc(a.model)}</span><span class="lbl">${a.data ? 'threshold ' + a.threshold + ' % · ' + a.infer_us + ' µs' : 'sensor sends no data'}</span>
          <button class="btn chip" data-unload="${s}">remove</button>
          <div class="aitop">${esc(top)} <small>${a.score} %</small></div>
          ${a.labels.map((l, i) => `<div class="aip"><span>${esc(l)}</span><div class="bar"><i style="width:${a.prob[i]}%"></i></div><small>${a.prob[i]}</small></div>`).join('')}</div>`;
      }).join('');
    } catch (e) { /* board busy or offline */ }
    liveBusy = false;
  }

  /* ---------- wiring ---------- */
  async function switchSrc(src) {
    S.src = src; S.sel = -1;
    const d = await dbLoad(src);
    if (d && d.labels) S.data[src] = d;
    $('aiName').value = '';
    plot(null, src); status(''); render();
  }
  document.addEventListener('DOMContentLoaded', async () => {
    if (!$('aiCard')) return;
    S.db = await dbOpen();
    $('aiTabs').addEventListener('click', (e) => { const s = e.target.dataset.src; if (s && !S.busy) switchSrc(s); });
    $('aiAddLab').addEventListener('click', () => {
      const v = $('aiNewLab').value.trim(), d = S.data[S.src];
      if (!v) return;
      if (new TextEncoder().encode(v).length > 23) { toast('label: 23 bytes max (about 7 Thai letters)'); return; }
      if (d.labels.length >= 8) { toast('8 labels max'); return; }
      if (d.labels.includes(v)) { toast('already there'); return; }
      d.labels.push(v); $('aiNewLab').value = ''; dbSave(S.src); render();
    });
    $('aiNewLab').addEventListener('keydown', (e) => { if (e.key === 'Enter') $('aiAddLab').click(); });
    $('aiLabels').addEventListener('click', (e) => {
      const t = e.target, d = S.data[S.src];
      if (t.id === 'aiEx') { e.preventDefault(); d.labels = EXAMPLES[S.src].slice(); dbSave(S.src); render(); return; }
      if (t.dataset.rec) record(+t.dataset.rec, 1);
      if (t.dataset.rec10) record(+t.dataset.rec10, 10);
      if (t.dataset.show) {
        const lab = d.labels[+t.dataset.show], idx = d.samples.map((s, i) => (s.label === lab ? i : -1)).filter((i) => i >= 0);
        if (!idx.length) return;
        const cur = idx.indexOf(S.sel); S.sel = idx[(cur + 1) % idx.length];
        plot(d.samples[S.sel].raw, S.src);
        status(`“${lab}” sample ${idx.indexOf(S.sel) + 1}/${idx.length}` + (S.src === 'sound' ? ' — press ▶ to listen' : ''), 0);
      }
      if (t.dataset.del) {
        const lab = d.labels[+t.dataset.del];
        if (!confirm(`Delete label “${lab}” and its ${d.samples.filter((s) => s.label === lab).length} samples?`)) return;
        d.labels.splice(+t.dataset.del, 1); d.samples = d.samples.filter((s) => s.label !== lab); dbSave(S.src); render();
      }
    });
    $('aiPlay').addEventListener('click', () => { const d = S.data[S.src]; if (S.src === 'sound' && d.samples[S.sel]) play(d.samples[S.sel].raw); });
    $('aiDelSample').addEventListener('click', () => {
      const d = S.data[S.src]; if (S.sel < 0 || !d.samples[S.sel]) return;
      d.samples.splice(S.sel, 1); S.sel = -1; plot(null, S.src); status('sample deleted', 0); dbSave(S.src); render();
    });
    $('aiStop').addEventListener('click', () => { S.stop = true; });
    $('aiTrain').addEventListener('click', train);
    $('aiTestBtn').addEventListener('click', testOnce);
    $('aiDeploy').addEventListener('click', deploy);
    $('aiThr').addEventListener('input', () => { $('aiThrV').textContent = $('aiThr').value + ' %'; });
    $('aiDl').addEventListener('click', () => { const m = S.model[S.src]; if (m) download((($('aiName').value || S.src).replace(/[^\w฀-๿-]+/g, '_')) + '.cai', AI.toCAI1(m), 'application/octet-stream'); });
    $('aiExport').addEventListener('click', () => { const d = S.data[S.src]; download('cuee-ai-' + S.src + '.json', AI.datasetToJSON(S.src, d.labels, d.samples), 'application/json'); });
    $('aiImport').addEventListener('change', async (e) => {
      const f = e.target.files[0]; e.target.value = '';
      if (!f) return;
      try {
        const ds = AI.datasetFromJSON(await f.text()), d = S.data[ds.src];
        ds.labels.forEach((l) => { if (!d.labels.includes(l) && d.labels.length < 8) d.labels.push(l); });
        ds.samples.forEach((s) => { if (d.labels.includes(s.label)) d.samples.push(s); });
        dbSave(ds.src); await switchSrc(ds.src); toast(`imported ${ds.samples.length} ${ds.src} samples`);
      } catch (err) { toast(err.message); }
    });
    $('aiClear').addEventListener('click', () => {
      if (!confirm('Delete every ' + S.src + ' sample and label in this browser?')) return;
      S.data[S.src] = { labels: [], samples: [] }; S.model[S.src] = null; S.report[S.src] = null; dbSave(S.src); plot(null, S.src); render();
    });
    $('aiLive').addEventListener('click', async (e) => {
      const s = e.target.dataset.unload;
      if (!s || !confirm('Remove the ' + s + ' model from the board?')) return;
      await post('/api/ai/unload', 'src=' + s); pollLive();
    });
    await switchSrc('motion');
    setInterval(pollLive, 1000); pollLive();
  });
})();
