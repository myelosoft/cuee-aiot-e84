// Node side of ai_parity: features + training + prediction with the browser code.
//   node ai_parity.js <workdir>   (reads job.json, writes js_*.f32, js_<src>.cai, js_out.json)
const fs = require('fs'), path = require('path');
const AI = require('../../proj_cm33_ns/web/ai_core.js');
const dir = process.argv[2];
const job = JSON.parse(fs.readFileSync(path.join(dir, 'job.json')));
const toAB = (b) => b.buffer.slice(b.byteOffset, b.byteOffset + b.byteLength);
(async () => {
  const out = { pred: {}, report: {} };
  for (const f of job.raw) {                      // features for parity
    const raw = toAB(fs.readFileSync(path.join(dir, f.file)));
    const ft = AI.features(f.src, raw);
    fs.writeFileSync(path.join(dir, 'js_' + f.file + '.f32'), Buffer.from(ft.buffer));
  }
  for (const d of job.datasets) {                 // train like the browser does
    const ds = AI.datasetFromJSON(fs.readFileSync(path.join(dir, d.file), 'utf8'));
    const X = ds.samples.map((s) => AI.features(ds.src, s.raw));
    const y = ds.samples.map((s) => ds.labels.indexOf(s.label));
    const t0 = Date.now();
    const { model, report } = await AI.train(X, y, ds.labels, { src: ds.src, name: 'test ' + ds.src, hidden: d.hidden, epochs: d.epochs });
    report.ms = Date.now() - t0;
    out.report[ds.src] = report;
    const buf = AI.toCAI1(model);
    fs.writeFileSync(path.join(dir, 'js_' + ds.src + '.cai'), Buffer.from(buf));
    const back = AI.fromCAI1(buf);                // round trip
    out.pred[ds.src] = job.raw.filter((f) => f.src === ds.src).map((f) => Array.from(AI.predict(back, AI.features(ds.src, toAB(fs.readFileSync(path.join(dir, f.file)))))));
  }
  fs.writeFileSync(path.join(dir, 'js_out.json'), JSON.stringify(out));
})();
