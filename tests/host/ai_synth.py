# Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
# SPDX-License-Identifier: Apache-2.0
"""Deterministic synthetic sensor windows for the AI tests (not real data)."""
import numpy as np

TAU = 2 * np.pi


def motion(label, r):
    t = np.arange(100) / 50.0
    x = r.normal(0, 0.05, (100, 6))
    x[:, 2] += 9.81
    if label == 'wave':
        f = r.uniform(1.5, 2.5)
        x[:, 1] += 6 * np.sin(TAU * f * t + r.uniform(0, 6))
        x[:, 5] += 120 * np.cos(TAU * f * t)
    elif label == 'shake':
        f = r.uniform(4, 5)
        x[:, 0] += 10 * np.sin(TAU * f * t + r.uniform(0, 6))
        x[:, 3] += 200 * np.sin(TAU * f * t)
    elif label == 'tilt':
        x[:, 0] += 6
        x[:, 2] -= 3
    return x.astype('<f4')


def sound(label, r):
    t = np.arange(16000) / 16000.0
    s = r.normal(0, 200, 16000)
    if label == 'tone':
        s += 6000 * np.sin(TAU * r.uniform(900, 1100) * t)
    elif label == 'whistle':
        f0 = r.uniform(2500, 3000)
        s += 5000 * np.sin(TAU * (f0 * t + 400 * t * t))
    elif label == 'clap':
        for c in range(r.integers(1, 3)):
            i = r.integers(500, 14000)
            n = 800
            s[i:i + n] += r.normal(0, 9000, n) * np.exp(-np.arange(n) / 150)
    return np.clip(s, -32768, 32767).astype('<i2')


def radar(label, r):
    base = 50 + 400 * np.exp(-np.arange(32) / 6.0)
    p = np.tile(base, (20, 1)) + r.normal(0, 3, (20, 32))
    if label == 'approach':
        for t in range(20):
            b = int(24 - t)
            p[t, max(b, 0)] += 300
    elif label == 'wave':
        for t in range(20):
            p[t, 6:9] += 200 * (1 + np.sin(TAU * 3 * t / 20))
    return np.maximum(p, 0).astype('<f4')


GEN = {'motion': (motion, ['idle', 'wave', 'shake', 'tilt']),
       'sound': (sound, ['quiet', 'tone', 'whistle', 'clap']),
       'radar': (radar, ['empty', 'approach', 'wave'])}
