#!/usr/bin/env python3
# Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
# SPDX-License-Identifier: Apache-2.0
"""AI Studio outside the browser: features, training, CAI1 models, deploy.

AIoT PSoC Edge E84 by NKR ESID CUEE. Needs only numpy.

    python3 tools/ai/cuee_ai.py info  dataset.json            # what is in a dataset
    python3 tools/ai/cuee_ai.py train dataset.json -o gesture.cai --hidden 32 --epochs 80
    python3 tools/ai/cuee_ai.py eval  gesture.cai dataset.json # accuracy + confusion matrix
    python3 tools/ai/cuee_ai.py deploy gesture.cai --host 192.168.1.57
    python3 tools/ai/cuee_ai.py capture motion --host 192.168.1.57 -o one.bin

dataset.json is the file "Export" writes in AI Studio (web dashboard). The
feature maths is the same as proj_cm55/ai/ai_dsp.c and the browser's
ai_core.js; tests/host/ai_parity.sh checks that they agree.
"""
import argparse
import base64
import json
import struct
import sys
import urllib.request

import numpy as np

SRC = {
    'motion': dict(id=0, raw=100 * 6 * 4, feats=96, dtype='<f4', shape=(100, 6)),
    'sound': dict(id=1, raw=16000 * 2, feats=408, dtype='<i2', shape=(16000,)),
    'radar': dict(id=2, raw=20 * 32 * 4, feats=336, dtype='<f4', shape=(20, 32)),
}
SRC_NAMES = ['motion', 'sound', 'radar']
TAU = 6.28318530717958647692


# ----------------------------------------------------------------------------- features
def motion_features(x):
    x = np.asarray(x, dtype=np.float64).reshape(100, 6)
    n = 100
    out = []
    i = np.arange(n)
    for a in range(6):
        v = x[:, a]
        mean = v.mean()
        d = v - mean
        zc = int(np.sum((d[:-1] < 0) != (d[1:] < 0)))
        out += [mean, np.sqrt(np.mean(d * d)), v.min(), v.max(), np.mean(np.abs(np.diff(v))), zc / n]
        for k in range(1, 11):
            ang = TAU * ((k * i) % n) / n
            sr = np.sum(d * np.cos(ang))
            si = -np.sum(d * np.sin(ang))
            out.append(np.sqrt(sr * sr + si * si) / n)
    return np.array(out, dtype=np.float32)


def _mel_edges():
    hz2mel = lambda f: 2595 * np.log10(1 + f / 700)
    mel2hz = lambda m: 700 * (10 ** (m / 2595) - 1)
    lo, hi = hz2mel(50.0), hz2mel(8000.0)
    return [mel2hz(lo + (hi - lo) * i / 25) for i in range(26)]


_W = None


def _mel_weights():
    global _W
    if _W is None:
        e = _mel_edges()
        hz = np.arange(513) * (16000 / 1024)
        W = np.zeros((24, 513))
        for b in range(24):
            l, c, r = e[b], e[b + 1], e[b + 2]
            up = (hz > l) & (hz < c)
            dn = (hz >= c) & (hz < r)
            W[b, up] = (hz[up] - l) / (c - l)
            W[b, dn] = (r - hz[dn]) / (r - c)
        _W = W
    return _W


def sound_features(s):
    s = np.asarray(s, dtype=np.float64).reshape(-1)[:16000] / 32768.0
    win = 0.5 - 0.5 * np.cos(TAU * np.arange(1024) / 1024)
    W = _mel_weights()
    out = []
    for f in range(15):
        fr = s[f * 1024:(f + 1) * 1024]
        X = np.fft.rfft((fr - fr.mean()) * win)
        out.append(np.log(W @ (X.real ** 2 + X.imag ** 2) + 1e-6))
    m = np.array(out, dtype=np.float32)               # 15 x 24
    return np.concatenate([m.reshape(-1), m.mean(0), m.max(0)]).astype(np.float32)


def radar_features(p):
    p = np.asarray(p, dtype=np.float64).reshape(20, 32)
    q = p[:, 0::2] + p[:, 1::2]                       # 20 x 16
    prev = np.vstack([q[:1], q[:-1]])
    mot = np.log(1 + np.abs(q - prev))
    return np.concatenate([mot.reshape(-1), np.log(1 + q.mean(axis=0))]).astype(np.float32)


def raw_to_array(src, raw):
    return np.frombuffer(raw, dtype=SRC[src]['dtype']).reshape(SRC[src]['shape'])


def features(src, raw):
    a = raw_to_array(src, raw) if isinstance(raw, (bytes, bytearray)) else raw
    return {'motion': motion_features, 'sound': sound_features, 'radar': radar_features}[src](a)


# ----------------------------------------------------------------------------- dataset
def load_dataset(path):
    d = json.load(open(path, encoding='utf-8'))
    if d.get('format') != 'cuee-ai-dataset' or d.get('source') not in SRC:
        sys.exit('%s: not a CUEE AI dataset' % path)
    src, labels = d['source'], d['labels']
    X, y = [], []
    for s in d['samples']:
        raw = base64.b64decode(s['data'])
        if len(raw) != SRC[src]['raw'] or s['label'] not in labels:
            continue
        X.append(features(src, raw))
        y.append(labels.index(s['label']))
    return src, labels, np.array(X), np.array(y)


# ----------------------------------------------------------------------------- model
def write_cai1(path_or_none, src, name, labels, threshold, mean, scale, layers):
    h1 = layers[0][0].shape[0]
    h2 = layers[1][0].shape[0] if len(layers) == 3 else 0
    n_in = layers[0][0].shape[1]
    hdr = bytearray(240)
    hdr[0:4] = b'CAI1'
    struct.pack_into('<HBBHHHHf', hdr, 4, 1, SRC[src]['id'], len(labels), n_in, h1, h2, 0, threshold)

    def put(off, text, n):
        b = text.encode('utf-8')[:n]
        while b and len(b) < len(text.encode('utf-8')) and (b[-1] & 0xC0) == 0x80:
            b = b[:-1]
        while b:
            try:
                b.decode('utf-8')
                break
            except UnicodeDecodeError:
                b = b[:-1]
        hdr[off:off + len(b)] = b
    put(20, name, 28)
    for i, l in enumerate(labels):
        put(48 + i * 24, l, 23)
    body = [np.asarray(mean, '<f4'), np.asarray(scale, '<f4')]
    for w, b in layers:
        body += [np.asarray(w, '<f4').reshape(-1), np.asarray(b, '<f4')]
    blob = bytes(hdr) + b''.join(a.tobytes() for a in body)
    if path_or_none:
        open(path_or_none, 'wb').write(blob)
    return blob


def read_cai1(blob):
    if blob[:4] != b'CAI1':
        raise ValueError('not a CAI1 model')
    ver, sid, k, n_in, h1, h2, _, thr = struct.unpack_from('<HBBHHHHf', blob, 4)
    txt = lambda o, n: blob[o:o + n].split(b'\0')[0].decode('utf-8', 'replace')
    f = np.frombuffer(blob, '<f4', offset=240)
    o = 0

    def take(n):
        nonlocal o
        a = f[o:o + n]
        o += n
        return a
    m = dict(src=SRC_NAMES[sid], name=txt(20, 28), labels=[txt(48 + i * 24, 23) for i in range(k)],
             threshold=thr, mean=take(n_in), scale=take(n_in), layers=[])
    sizes = [n_in, h1] + ([h2] if h2 else []) + [k]
    for a, b in zip(sizes[:-1], sizes[1:]):
        m['layers'].append((take(a * b).reshape(b, a), take(b)))
    if o != len(f):
        raise ValueError('size mismatch')
    return m


def predict(m, x):
    h = (np.asarray(x, np.float64) - m['mean']) * m['scale']
    for i, (w, b) in enumerate(m['layers']):
        h = w.astype(np.float64) @ h + b
        if i < len(m['layers']) - 1:
            h = np.maximum(h, 0)
    e = np.exp(h - h.max())
    return e / e.sum()


def train(X, y, n_cls, hidden=(32, 0), epochs=80, lr=0.003, batch=16, l2=1e-4, noise=0.1, seed=1, val=0.2, roll=None):
    """roll=(frames, width): also train on copies moved in time (sound: (15, 24))"""
    r = np.random.default_rng(seed)
    tr, va = [], []
    for c in range(n_cls):
        idx = r.permutation(np.where(y == c)[0])
        nv = int(round(len(idx) * val)) if len(idx) >= 5 else 0
        va += list(idx[:nv])
        tr += list(idx[nv:])
    mean = X[tr].mean(0)
    scale = 1 / np.maximum(X[tr].std(0), 1e-3)
    Z = (X - mean) * scale
    sizes = [X.shape[1]] + [h for h in hidden if h] + [n_cls]
    W = [r.normal(0, np.sqrt(2 / a), (b, a)) for a, b in zip(sizes[:-1], sizes[1:])]
    B = [np.zeros(b) for b in sizes[1:]]
    mW = [np.zeros_like(w) for w in W]; vW = [np.zeros_like(w) for w in W]
    mB = [np.zeros_like(b) for b in B]; vB = [np.zeros_like(b) for b in B]
    t = 0
    tr = np.array(tr)
    for ep in range(epochs):
        order = r.permutation(tr)
        for s in range(0, len(order), batch):
            idx = order[s:s + batch]
            zb = Z[idx].copy()
            if roll:
                fr, wd = roll
                for j, i in enumerate(idx):
                    if r.random() < 0.5:
                        xr = X[i].copy()
                        xr[:fr * wd] = np.roll(X[i][:fr * wd].reshape(fr, wd), r.integers(1, fr), axis=0).reshape(-1)
                        zb[j] = (xr - mean) * scale
            a = [zb + r.normal(0, noise, zb.shape)]
            for i, (w, b) in enumerate(zip(W, B)):
                h = a[-1] @ w.T + b
                a.append(np.maximum(h, 0) if i < len(W) - 1 else h)
            p = np.exp(a[-1] - a[-1].max(1, keepdims=True))
            p /= p.sum(1, keepdims=True)
            d = p.copy()
            d[np.arange(len(idx)), y[idx]] -= 1
            d /= len(idx)
            t += 1
            for i in range(len(W) - 1, -1, -1):
                gw = d.T @ a[i] + l2 * W[i]
                gb = d.sum(0)
                if i > 0:
                    d = (d @ W[i]) * (a[i] > 0)
                for P, G, M, V in ((W, gw, mW, vW), (B, gb, mB, vB)):
                    M[i] = 0.9 * M[i] + 0.1 * G
                    V[i] = 0.999 * V[i] + 0.001 * G * G
                    P[i] -= lr * np.sqrt(1 - 0.999 ** t) / (1 - 0.9 ** t) * M[i] / (np.sqrt(V[i]) + 1e-8)
    layers = list(zip(W, B))
    return mean, scale, layers, np.array(va, dtype=int)


def confusion(m, X, y, labels):
    cm = np.zeros((len(labels), len(labels)), int)
    for x, c in zip(X, y):
        cm[c, int(np.argmax(predict(m, x)))] += 1
    return cm


def print_cm(cm, labels):
    w = max(8, max(len(l) for l in labels) + 1)
    print(' ' * w + ''.join(l[:w - 1].rjust(w) for l in labels))
    for l, row in zip(labels, cm):
        print(l[:w - 1].ljust(w) + ''.join(str(v).rjust(w) for v in row))
    print('accuracy %.1f %%' % (100 * np.trace(cm) / max(cm.sum(), 1)))


# ----------------------------------------------------------------------------- board
def http(host, path, data=None, ctype='application/octet-stream', timeout=10):
    req = urllib.request.Request('http://%s%s' % (host, path), data=data, method='POST' if data is not None else 'GET')
    if data is not None:
        req.add_header('Content-Type', ctype)
    return urllib.request.urlopen(req, timeout=timeout).read()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest='cmd', required=True)
    p = sub.add_parser('info'); p.add_argument('dataset')
    p = sub.add_parser('train'); p.add_argument('dataset'); p.add_argument('-o', '--out', required=True)
    p.add_argument('--hidden', default='32', help='e.g. 32 or 64,16'); p.add_argument('--epochs', type=int, default=80)
    p.add_argument('--lr', type=float, default=0.003); p.add_argument('--threshold', type=float, default=0.6)
    p.add_argument('--name', default=''); p.add_argument('--seed', type=int, default=1)
    p = sub.add_parser('eval'); p.add_argument('model'); p.add_argument('dataset')
    p = sub.add_parser('deploy'); p.add_argument('model'); p.add_argument('--host', required=True)
    p = sub.add_parser('capture'); p.add_argument('source', choices=SRC_NAMES); p.add_argument('--host', required=True)
    p.add_argument('-o', '--out', required=True)
    a = ap.parse_args()

    if a.cmd == 'info':
        src, labels, X, y = load_dataset(a.dataset)
        print('source %s, %d samples, %d features' % (src, len(y), X.shape[1] if len(X) else 0))
        for i, l in enumerate(labels):
            print('  %-16s %d' % (l, int(np.sum(y == i))))
    elif a.cmd == 'train':
        src, labels, X, y = load_dataset(a.dataset)
        hidden = [int(v) for v in a.hidden.split(',')] + [0]
        mean, scale, layers, va = train(X, y, len(labels), hidden=hidden[:2], epochs=a.epochs, lr=a.lr, seed=a.seed,
                                        roll=(15, 24) if src == 'sound' else None)
        blob = write_cai1(a.out, src, a.name or a.out.rsplit('/', 1)[-1].split('.')[0], labels, a.threshold, mean, scale, layers)
        m = read_cai1(blob)
        print('wrote %s (%d bytes)' % (a.out, len(blob)))
        if len(va):
            print('validation (%d samples):' % len(va))
            print_cm(confusion(m, X[va], y[va], labels), labels)
    elif a.cmd == 'eval':
        m = read_cai1(open(a.model, 'rb').read())
        src, labels, X, y = load_dataset(a.dataset)
        print_cm(confusion(m, X, y, m['labels']), m['labels'])
    elif a.cmd == 'deploy':
        blob = open(a.model, 'rb').read()
        m = read_cai1(blob)
        print(http(a.host, '/api/ai/model?src=' + m['src'], blob).decode())
    elif a.cmd == 'capture':
        raw = http(a.host, '/api/ai/capture?src=' + a.source, b'', timeout=15)
        open(a.out, 'wb').write(raw)
        print('%d bytes' % len(raw))


if __name__ == '__main__':
    main()
