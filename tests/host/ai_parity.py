#!/usr/bin/env python3
# Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
# SPDX-License-Identifier: Apache-2.0
"""Board (C) vs browser (JS) vs Python: same features, same model answers.

    python3 tests/host/ai_parity.py        (or bash tests/host/ai_parity.sh)
"""
import base64, json, os, subprocess, sys, tempfile
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
APP = os.path.abspath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, os.path.join(APP, 'tools', 'ai'))
sys.path.insert(0, HERE)
import cuee_ai as P          # noqa: E402
import ai_synth as S         # noqa: E402

work = tempfile.mkdtemp(prefix='cuee_ai_')
cc = os.environ.get('CC', 'gcc')
exe = os.path.join(work, 'ai_host')
os.environ['ASAN_OPTIONS'] = 'detect_leaks=0'
subprocess.check_call([cc, '-O1', '-g', '-Wall', '-Wextra', '-fsanitize=address,undefined', '-I', os.path.join(APP, 'proj_cm55', 'ai'),
                       os.path.join(HERE, 'ai_host.c'), os.path.join(APP, 'proj_cm55', 'ai', 'ai_dsp.c'),
                       os.path.join(APP, 'proj_cm55', 'ai', 'ai_model.c'), '-lm', '-o', exe])
fails = 0
def check(ok, what):
    global fails
    print(('  ok   ' if ok else '  FAIL ') + what)
    fails += 0 if ok else 1

r = np.random.default_rng(7)
job = {'raw': [], 'datasets': []}
test = {}
for src, (gen, labels) in S.GEN.items():
    samples = []
    for lab in labels:
        for _ in range(16):
            samples.append({'label': lab, 't': 0, 'data': base64.b64encode(gen(lab, r).tobytes()).decode()})
    fn = 'ds_%s.json' % src
    json.dump({'format': 'cuee-ai-dataset', 'version': 1, 'source': src, 'labels': labels, 'samples': samples},
              open(os.path.join(work, fn), 'w'))
    job['datasets'].append({'file': fn, 'hidden': [32, 16] if src == 'sound' else [24, 0], 'epochs': 40})
    test[src] = []
    for i, lab in enumerate(labels * 2):                         # fresh samples, not in training
        f = '%s_%d.bin' % (src, i)
        open(os.path.join(work, f), 'wb').write(gen(lab, r).tobytes())
        job['raw'].append({'src': src, 'file': f})
        test[src].append((f, labels.index(lab)))
json.dump(job, open(os.path.join(work, 'job.json'), 'w'))
subprocess.check_call(['node', os.path.join(HERE, 'ai_parity.js'), work])
js = json.load(open(os.path.join(work, 'js_out.json')))

print('features (C board code vs browser JS vs Python numpy):')
for src in S.GEN:
    worst_js = worst_py = 0.0
    for f, _ in test[src]:
        raw = open(os.path.join(work, f), 'rb').read()
        subprocess.check_call([exe, 'feat', src, os.path.join(work, f), os.path.join(work, 'c_' + f + '.f32')])
        c = np.fromfile(os.path.join(work, 'c_' + f + '.f32'), '<f4').astype(np.float64)
        j = np.fromfile(os.path.join(work, 'js_' + f + '.f32'), '<f4').astype(np.float64)
        p = P.features(src, raw).astype(np.float64)
        tol = 1e-3 * (1 + np.abs(c))
        worst_js = max(worst_js, float(np.max(np.abs(c - j) / tol)))
        worst_py = max(worst_py, float(np.max(np.abs(c - p) / tol)))
    check(worst_js < 1 and worst_py < 1, '%-6s %d features  worst |C-JS| %.3f, |C-Py| %.3f of tolerance'
          % (src, len(c), worst_js, worst_py))

print('models trained in the browser code, run by the board code:')
for src in S.GEN:
    rep = js['report'][src]
    cai = os.path.join(work, 'js_%s.cai' % src)
    blob = open(cai, 'rb').read()
    m = P.read_cai1(blob)
    worst = 0.0
    correct = 0
    for (f, lab), pj in zip(test[src], js['pred'][src]):
        out = subprocess.check_output([exe, 'run', cai, os.path.join(work, f)]).decode().split()
        pc = np.array([float(v) for v in out])
        pp = P.predict(m, P.features(src, open(os.path.join(work, f), 'rb').read()))
        worst = max(worst, float(np.max(np.abs(pc - np.array(pj)))), float(np.max(np.abs(pc - pp))))
        correct += int(np.argmax(pc) == lab)
    check(worst < 2e-3, '%-6s %d bytes, trained in %d ms (val acc %s); C/JS/Py probabilities differ by at most %.2g'
          % (src, len(blob), rep['ms'], rep['vacc'], worst))
    check(correct >= 0.9 * len(test[src]), '%-6s unseen samples: %d / %d right on the board code' % (src, correct, len(test[src])))

print('Python trainer -> CAI1 -> board code:')
src, labels, X, y = P.load_dataset(os.path.join(work, 'ds_motion.json'))
mean, scale, layers, va = P.train(X, y, len(labels), hidden=(16, 8), epochs=30)
pcai = os.path.join(work, 'py_motion.cai')
P.write_cai1(pcai, src, 'กราฟท่าทาง-ยาวมากเกินไปจริงๆ', labels, 0.6, mean, scale, layers)
check(subprocess.call([exe, 'check', pcai], stdout=subprocess.DEVNULL) == 0, 'python model with 2 hidden layers and a long Thai name parses')
m = P.read_cai1(open(pcai, 'rb').read())
check(m['name'].encode('utf-8') == m['name'].encode('utf-8') and len(m['name'].encode()) <= 28 and '�' not in m['name'],
      'name cut on a whole UTF-8 character: %r' % m['name'])
f, lab = test['motion'][1]
out = subprocess.check_output([exe, 'run', pcai, os.path.join(work, f)]).decode().split()
check(abs(float(out[0]) - P.predict(m, P.features('motion', open(os.path.join(work, f), 'rb').read()))[0]) < 1e-4, 'same answer')

print('bad files are refused by the board code:')
good = bytearray(open(os.path.join(work, 'js_motion.cai'), 'rb').read())
for what, b in [('truncated', good[:-4]), ('wrong magic', b'XAI1' + good[4:]), ('NaN weight', good[:260] + bytes([0, 0, 0xC0, 0x7F]) + good[264:]),
                ('9 labels', good[:7] + bytes([9]) + good[8:])]:
    p = os.path.join(work, 'bad.cai')
    open(p, 'wb').write(bytes(b))
    out = subprocess.run([exe, 'check', p], capture_output=True, text=True).stdout.strip()
    check(out != 'ok', '%-11s -> %s' % (what, out))
print('%s (%s)' % ('ALL OK' if not fails else '%d FAILED' % fails, work))
sys.exit(1 if fails else 0)
