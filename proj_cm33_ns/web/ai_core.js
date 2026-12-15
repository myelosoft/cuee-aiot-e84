/* ai_core.js — AI Studio maths: features, training, CAI1 model files.
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * Same formulas as proj_cm55/ai/ai_dsp.c and ai_model.c (board) and
 * tools/ai/cuee_ai.py (Python). tests/host/ai_parity.sh compares all three.
 * Runs in the browser (inlined into the dashboard by tools/embed_web.py) and in
 * Node.js (require('./ai_core.js')) for the tests. No libraries.
 */
(function (root) {
  'use strict';
  const SRC = {
    motion: { id: 0, raw: 100 * 6 * 4, feats: 96, ms: 2000, kind: 'f32' },
    sound:  { id: 1, raw: 16000 * 2,   feats: 408, ms: 1000, kind: 'i16' },
    radar:  { id: 2, raw: 20 * 32 * 4, feats: 336, ms: 1000, kind: 'f32' },
  };
  const SRC_NAMES = ['motion', 'sound', 'radar'];

  /* ---------- tables / FFT (identical algorithm to ai_dsp.c) ---------- */
  const TAU = 6.28318530717958647692;
  const COS = new Float64Array(512), SIN = new Float64Array(512);
  for (let k = 0; k < 512; k++) { COS[k] = Math.cos(TAU * k / 1024); SIN[k] = Math.sin(TAU * k / 1024); }
  const hann = (n) => { const w = new Float64Array(n); for (let i = 0; i < n; i++) w[i] = 0.5 - 0.5 * Math.cos(TAU * i / n); return w; };
  const HANN1024 = hann(1024);

  function fft(re, im, n) {
    for (let i = 1, j = 0; i < n; i++) {
      let bit = n >> 1;
      for (; j & bit; bit >>= 1) j ^= bit;
      j ^= bit;
      if (i < j) { let t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
    }
    for (let m = 2; m <= n; m <<= 1) {
      const half = m >> 1, step = 1024 / m;
      for (let k = 0; k < half; k++) {
        const wr = COS[k * step], wi = -SIN[k * step];
        for (let i = k; i < n; i += m) {
          const l = i + half;
          const tr = wr * re[l] - wi * im[l], ti = wr * im[l] + wi * re[l];
          re[l] = re[i] - tr; im[l] = im[i] - ti; re[i] += tr; im[i] += ti;
        }
      }
    }
  }

  /* ---------- features ---------- */
  function motionFeatures(x /* Float32Array(600) */) {
    const n = 100, A = 6, out = new Float32Array(96);
    let o = 0;
    for (let a = 0; a < A; a++) {
      let mean = 0, mn = x[a], mx = x[a];
      for (let i = 0; i < n; i++) { const v = x[i * A + a]; mean += v; if (v < mn) mn = v; if (v > mx) mx = v; }
      mean /= n;
      let vr = 0, step = 0, zc = 0;
      for (let i = 0; i < n; i++) {
        const d = x[i * A + a] - mean;
        vr += d * d;
        if (i > 0) {
          const p = x[(i - 1) * A + a];
          step += Math.abs(x[i * A + a] - p);
          if ((p - mean < 0) !== (d < 0)) zc++;
        }
      }
      out[o++] = mean; out[o++] = Math.sqrt(vr / n); out[o++] = mn; out[o++] = mx;
      out[o++] = step / (n - 1); out[o++] = zc / n;
      for (let k = 1; k <= 10; k++) {
        let sr = 0, si = 0;
        for (let i = 0; i < n; i++) {
          const d = x[i * A + a] - mean, ang = TAU * ((k * i) % n) / n;
          sr += d * Math.cos(ang); si -= d * Math.sin(ang);
        }
        out[o++] = Math.sqrt(sr * sr + si * si) / n;
      }
    }
    return out;
  }

  const hzToMel = (f) => 2595 * Math.log10(1 + f / 700);
  const melToHz = (m) => 700 * (Math.pow(10, m / 2595) - 1);
  function soundFeatures(s /* Int16Array(16000) */) {
    const N = 1024, MELS = 24, FR = 15, out = new Float32Array((FR + 2) * MELS);
    const lo = hzToMel(50), hi = hzToMel(8000), edge = [];
    for (let i = 0; i < MELS + 2; i++) edge.push(melToHz(lo + (hi - lo) * i / (MELS + 1)));
    const binHz = 16000 / N, re = new Float64Array(N), im = new Float64Array(N);
    for (let f = 0; f < FR; f++) {
      const b0 = f * N;
      let mean = 0;
      for (let i = 0; i < N; i++) mean += s[b0 + i] / 32768;
      mean /= N;
      for (let i = 0; i < N; i++) { re[i] = (s[b0 + i] / 32768 - mean) * HANN1024[i]; im[i] = 0; }
      fft(re, im, N);
      for (let b = 0; b < MELS; b++) {
        const l = edge[b], c = edge[b + 1], r = edge[b + 2];
        let e = 0;
        for (let k = 0; k <= N / 2; k++) {
          const hz = k * binHz;
          let w = 0;
          if (hz > l && hz < c) w = (hz - l) / (c - l); else if (hz >= c && hz < r) w = (r - hz) / (r - c);
          if (w > 0) e += w * (re[k] * re[k] + im[k] * im[k]);
        }
        out[f * MELS + b] = Math.log(e + 1e-6);
      }
    }
    for (let b = 0; b < MELS; b++) {                 /* mean and max over the frames */
      let sum = 0, mx = out[b];
      for (let f = 0; f < FR; f++) { const v = out[f * MELS + b]; sum += v; if (v > mx) mx = v; }
      out[FR * MELS + b] = sum / FR; out[(FR + 1) * MELS + b] = mx;
    }
    return out;
  }

  function radarFeatures(p /* Float32Array(640) */) {
    const T = 20, B = 32, G = 16, out = new Float32Array((T + 1) * G), mean = new Float64Array(G);
    for (let t = 0; t < T; t++) {
      const tp = t > 0 ? t - 1 : 0;
      for (let b = 0; b < G; b++) {
        const q = p[t * B + 2 * b] + p[t * B + 2 * b + 1], pr = p[tp * B + 2 * b] + p[tp * B + 2 * b + 1];
        out[t * G + b] = Math.log(1 + Math.abs(q - pr));
        mean[b] += q;
      }
    }
    for (let b = 0; b < G; b++) out[T * G + b] = Math.log(1 + mean[b] / T);
    return out;
  }

  /* raw bytes (as captured from the board) -> typed array -> features */
  function rawToArray(src, buf) {
    const ab = buf instanceof ArrayBuffer ? buf : buf.buffer.slice(buf.byteOffset, buf.byteOffset + buf.byteLength);
    return SRC[src].kind === 'i16' ? new Int16Array(ab) : new Float32Array(ab);
  }
  function features(src, raw) {
    const a = (raw instanceof Int16Array || raw instanceof Float32Array) ? raw : rawToArray(src, raw);
    if (src === 'motion') return motionFeatures(a);
    if (src === 'sound') return soundFeatures(a);
    return radarFeatures(a);
  }

  /* ---------- small deterministic PRNG ---------- */
  function rng(seed) {
    let a = seed >>> 0;
    return function () {
      a = (a + 0x6D2B79F5) >>> 0;
      let t = a;
      t = Math.imul(t ^ (t >>> 15), t | 1);
      t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
      return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
    };
  }
  function gauss(r) { let u = 0; while (u === 0) u = r(); return Math.sqrt(-2 * Math.log(u)) * Math.cos(TAU * r()); }

  /* ---------- the network ---------- */
  function newNet(nIn, hidden, nOut, r) {
    const sizes = [nIn].concat(hidden.filter((h) => h > 0), [nOut]);
    const L = [];
    for (let i = 0; i + 1 < sizes.length; i++) {
      const a = sizes[i], b = sizes[i + 1], w = new Float64Array(a * b), sd = Math.sqrt(2 / a);
      for (let j = 0; j < w.length; j++) w[j] = gauss(r) * sd;
      L.push({ nIn: a, nOut: b, w, b: new Float64Array(b) });
    }
    return L;
  }
  function forward(L, x, keep) {
    const acts = [x];
    let cur = x;
    for (let li = 0; li < L.length; li++) {
      const l = L[li], y = new Float64Array(l.nOut), last = li === L.length - 1;
      for (let o = 0; o < l.nOut; o++) {
        let s = l.b[o];
        const off = o * l.nIn;
        for (let i = 0; i < l.nIn; i++) s += l.w[off + i] * cur[i];
        y[o] = (!last && s < 0) ? 0 : s;
      }
      cur = y;
      if (keep) acts.push(y);
    }
    let mx = -Infinity;
    for (const v of cur) if (v > mx) mx = v;
    let sum = 0;
    const p = new Float64Array(cur.length);
    for (let i = 0; i < cur.length; i++) { p[i] = Math.exp(cur[i] - mx); sum += p[i]; }
    for (let i = 0; i < p.length; i++) p[i] /= sum;
    return keep ? { p, acts } : p;
  }

  /* Train. X: array of Float32Array features, y: label index per sample.
   * opts: hidden [h1, h2], epochs, lr, batch, l2, noise, seed, val (0..0.5),
   *       onEpoch(ep, {loss, acc, vacc}) -> return false to stop.
   * Returns a promise of {model, report}. */
  function train(X, y, labels, opts) {
    opts = Object.assign({ hidden: [32, 0], epochs: 60, lr: 0.003, batch: 16, l2: 1e-4, noise: 0.1, seed: 1, val: 0.2 }, opts || {});
    /* sound: also train on copies moved in time (whole frames, wrapping round),
     * so a clap is recognised wherever it falls in the second */
    const roll = opts.roll !== undefined ? opts.roll : (opts.src === 'sound' ? { frames: 15, width: 24 } : null);
    const r = rng(opts.seed), d = X[0].length, k = labels.length;
    /* stratified split */
    const byClass = labels.map(() => []);
    y.forEach((c, i) => byClass[c].push(i));
    const tr = [], va = [];
    byClass.forEach((idx) => {
      const s = idx.slice();
      for (let i = s.length - 1; i > 0; i--) { const j = Math.floor(r() * (i + 1)); const t = s[i]; s[i] = s[j]; s[j] = t; }
      const nv = s.length >= 5 ? Math.round(s.length * opts.val) : 0;
      s.forEach((v, i) => (i < nv ? va : tr).push(v));
    });
    /* normalisation from the training part */
    const mean = new Float64Array(d), scale = new Float64Array(d);
    tr.forEach((i) => { for (let j = 0; j < d; j++) mean[j] += X[i][j]; });
    for (let j = 0; j < d; j++) mean[j] /= tr.length;
    const vr = new Float64Array(d);
    tr.forEach((i) => { for (let j = 0; j < d; j++) { const t = X[i][j] - mean[j]; vr[j] += t * t; } });
    for (let j = 0; j < d; j++) scale[j] = 1 / Math.max(Math.sqrt(vr[j] / tr.length), 1e-3);
    const norm = (x) => { const z = new Float64Array(d); for (let j = 0; j < d; j++) z[j] = (x[j] - mean[j]) * scale[j]; return z; };
    const Ztr = tr.map((i) => norm(X[i])), Zva = va.map((i) => norm(X[i]));
    const Ytr = tr.map((i) => y[i]), Yva = va.map((i) => y[i]);

    const L = newNet(d, opts.hidden, k, r);
    const m = L.map((l) => ({ w: new Float64Array(l.w.length), b: new Float64Array(l.b.length) }));
    const v = L.map((l) => ({ w: new Float64Array(l.w.length), b: new Float64Array(l.b.length) }));
    let t = 0;
    const acc = (Z, Y) => { if (!Z.length) return null; let ok = 0; Z.forEach((z, i) => { const p = forward(L, z); let b = 0; for (let c = 1; c < k; c++) if (p[c] > p[b]) b = c; if (b === Y[i]) ok++; }); return ok / Z.length; };

    function epoch() {
      const order = Ztr.map((_, i) => i);
      for (let i = order.length - 1; i > 0; i--) { const j = Math.floor(r() * (i + 1)); const tt = order[i]; order[i] = order[j]; order[j] = tt; }
      let lossSum = 0;
      for (let s = 0; s < order.length; s += opts.batch) {
        const batch = order.slice(s, s + opts.batch);
        const g = L.map((l) => ({ w: new Float64Array(l.w.length), b: new Float64Array(l.b.length) }));
        for (const bi of batch) {
          let x = Ztr[bi];
          if (roll && r() < 0.5) {
            const sh = 1 + Math.floor(r() * (roll.frames - 1)), raw = X[tr[bi]], xr = Float64Array.from(raw);
            for (let f = 0; f < roll.frames; f++) for (let b = 0; b < roll.width; b++) xr[((f + sh) % roll.frames) * roll.width + b] = raw[f * roll.width + b];
            x = norm(xr);
          }
          if (opts.noise > 0) { const z = new Float64Array(d); for (let j = 0; j < d; j++) z[j] = x[j] + gauss(r) * opts.noise; x = z; }
          const { p, acts } = forward(L, x, true);
          lossSum += -Math.log(Math.max(p[Ytr[bi]], 1e-12));
          let delta = Float64Array.from(p); delta[Ytr[bi]] -= 1;
          for (let li = L.length - 1; li >= 0; li--) {
            const l = L[li], a = acts[li], gw = g[li].w, gb = g[li].b;
            const prev = li > 0 ? new Float64Array(l.nIn) : null;
            for (let o = 0; o < l.nOut; o++) {
              const dv = delta[o];
              if (dv === 0) continue;
              gb[o] += dv;
              const off = o * l.nIn;
              for (let i = 0; i < l.nIn; i++) { gw[off + i] += dv * a[i]; if (prev) prev[i] += dv * l.w[off + i]; }
            }
            if (prev) { for (let i = 0; i < l.nIn; i++) if (a[i] <= 0) prev[i] = 0; delta = prev; }
          }
        }
        t++;
        const b1 = 0.9, b2 = 0.999, lr = opts.lr * Math.sqrt(1 - Math.pow(b2, t)) / (1 - Math.pow(b1, t));
        L.forEach((l, li) => {
          ['w', 'b'].forEach((key) => {
            const P = l[key], G = g[li][key], M = m[li][key], V = v[li][key];
            for (let j = 0; j < P.length; j++) {
              let gj = G[j] / batch.length + (key === 'w' ? opts.l2 * P[j] : 0);
              M[j] = b1 * M[j] + (1 - b1) * gj; V[j] = b2 * V[j] + (1 - b2) * gj * gj;
              P[j] -= lr * M[j] / (Math.sqrt(V[j]) + 1e-8);
            }
          });
        });
      }
      return lossSum / Ztr.length;
    }

    return new Promise((resolve) => {
      let ep = 0, last = {};
      const step = () => {
        const loss = epoch();
        ep++;
        last = { loss, acc: acc(Ztr, Ytr), vacc: acc(Zva, Yva) };
        const go = opts.onEpoch ? opts.onEpoch(ep, last) : true;
        if (ep < opts.epochs && go !== false) { setTimeout(step, 0); return; }
        /* confusion matrix on validation (or training if no validation) */
        const Z = Zva.length ? Zva : Ztr, Y = Zva.length ? Yva : Ytr;
        const cm = labels.map(() => labels.map(() => 0));
        Z.forEach((z, i) => { const p = forward(L, z); let b = 0; for (let c = 1; c < k; c++) if (p[c] > p[b]) b = c; cm[Y[i]][b]++; });
        const model = { src: opts.src, name: opts.name || 'model', labels: labels.slice(), threshold: opts.threshold == null ? 0.6 : opts.threshold,
                        mean: Float32Array.from(mean), scale: Float32Array.from(scale), layers: L.map((l) => ({ nIn: l.nIn, nOut: l.nOut, w: Float32Array.from(l.w), b: Float32Array.from(l.b) })) };
        resolve({ model, report: Object.assign({ epochs: ep, train: tr.length, val: va.length, confusion: cm, on: Zva.length ? 'validation' : 'training' }, last) });
      };
      setTimeout(step, 0);
    });
  }

  /* inference with a model object (the board does exactly this in C) */
  function predict(model, feats) {
    const d = feats.length, z = new Float64Array(d);
    for (let j = 0; j < d; j++) z[j] = (feats[j] - model.mean[j]) * model.scale[j];
    return forward(model.layers, z);
  }

  /* ---------- CAI1 file ---------- */
  const enc = (s, n) => { const b = new TextEncoder().encode(s || ''); const o = new Uint8Array(n); let len = Math.min(b.length, n);
    while (len > 0 && len < b.length && (b[len] & 0xC0) === 0x80) len--;   /* whole UTF-8 characters only */
    o.set(b.subarray(0, len)); return o; };
  function toCAI1(model) {
    const L = model.layers, h1 = L[0].nOut, h2 = L.length === 3 ? L[1].nOut : 0, nIn = L[0].nIn, k = L[L.length - 1].nOut;
    const floats = [model.mean, model.scale];
    L.forEach((l) => { floats.push(l.w, l.b); });
    const nf = floats.reduce((s, a) => s + a.length, 0);
    const buf = new ArrayBuffer(240 + nf * 4), dv = new DataView(buf), u8 = new Uint8Array(buf);
    u8.set([67, 65, 73, 49], 0);                         /* "CAI1" */
    dv.setUint16(4, 1, true); dv.setUint8(6, SRC[model.src].id); dv.setUint8(7, k);
    dv.setUint16(8, nIn, true); dv.setUint16(10, h1, true); dv.setUint16(12, h2, true); dv.setUint16(14, 0, true);
    dv.setFloat32(16, model.threshold, true);
    u8.set(enc(model.name, 28), 20);
    for (let i = 0; i < 8; i++) u8.set(enc(model.labels[i] || '', 23), 48 + i * 24);
    let off = 240;
    floats.forEach((a) => { for (let i = 0; i < a.length; i++) { dv.setFloat32(off, a[i], true); off += 4; } });
    return buf;
  }
  function fromCAI1(buf) {
    const dv = new DataView(buf), u8 = new Uint8Array(buf), dec = (o, n) => new TextDecoder().decode(u8.subarray(o, o + n)).replace(/\0+$/, '');
    if (dec(0, 4) !== 'CAI1') throw new Error('not a CAI1 model');
    const src = SRC_NAMES[dv.getUint8(6)], k = dv.getUint8(7), nIn = dv.getUint16(8, true), h1 = dv.getUint16(10, true), h2 = dv.getUint16(12, true);
    let off = 240;
    const rd = (n) => { const a = new Float32Array(n); for (let i = 0; i < n; i++) { a[i] = dv.getFloat32(off, true); off += 4; } return a; };
    const model = { src, threshold: dv.getFloat32(16, true), name: dec(20, 28), labels: [], mean: rd(nIn), scale: rd(nIn), layers: [] };
    for (let i = 0; i < k; i++) model.labels.push(dec(48 + i * 24, 23));
    const sizes = [nIn, h1].concat(h2 ? [h2] : [], [k]);
    for (let i = 0; i + 1 < sizes.length; i++) model.layers.push({ nIn: sizes[i], nOut: sizes[i + 1], w: rd(sizes[i] * sizes[i + 1]), b: rd(sizes[i + 1]) });
    if (off !== buf.byteLength) throw new Error('size mismatch');
    return model;
  }

  /* ---------- dataset file ---------- */
  const b64 = (u8) => { let s = ''; for (let i = 0; i < u8.length; i += 0x8000) s += String.fromCharCode.apply(null, u8.subarray(i, i + 0x8000));
    return typeof btoa === 'function' ? btoa(s) : Buffer.from(s, 'binary').toString('base64'); };
  const unb64 = (s) => { const bin = typeof atob === 'function' ? atob(s) : Buffer.from(s, 'base64').toString('binary');
    const u = new Uint8Array(bin.length); for (let i = 0; i < bin.length; i++) u[i] = bin.charCodeAt(i); return u.buffer; };
  function datasetToJSON(src, labels, samples) {
    return JSON.stringify({ format: 'cuee-ai-dataset', version: 1, source: src, labels,
      samples: samples.map((s) => ({ label: s.label, t: s.t, data: b64(new Uint8Array(s.raw)) })) });
  }
  function datasetFromJSON(text) {
    const d = JSON.parse(text);
    if (d.format !== 'cuee-ai-dataset' || !SRC[d.source]) throw new Error('not a CUEE AI dataset');
    const samples = d.samples.map((s) => ({ label: s.label, t: s.t || 0, raw: unb64(s.data) }));
    samples.forEach((s) => { if (s.raw.byteLength !== SRC[d.source].raw) throw new Error('sample size does not match ' + d.source); });
    return { src: d.source, labels: d.labels, samples };
  }

  const api = { SRC, SRC_NAMES, fft, motionFeatures, soundFeatures, radarFeatures, features, rawToArray, train, predict,
                toCAI1, fromCAI1, datasetToJSON, datasetFromJSON, rng };
  root.CuAI = api;
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
})(typeof window !== 'undefined' ? window : globalThis);
