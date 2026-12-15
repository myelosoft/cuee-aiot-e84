#!/usr/bin/env python3
# Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
# SPDX-License-Identifier: Apache-2.0
"""
pt2fw.py - Ultralytics YOLO .pt  ->  int8 TFLite  ->  Vela (Ethos-U55-128)  ->  C source

AIoT PSoC Edge E84 by NKR ESID CUEE

Turns a YOLO detection or classification checkpoint (yolov8/yolo11 *.pt, your own
trained weights included) into a C file that the CM55 firmware links in.

    python tools/vision/pt2fw.py yolov8n.pt                    # -> detection slot
    python tools/vision/pt2fw.py yolov8n-cls.pt                # -> classification slot
    python tools/vision/pt2fw.py best.pt --imgsz 256 192 --calib my_images/

Pipeline
  1. Load the .pt with ultralytics, fuse Conv+BN.
  2. Replace the head's forward so the network ends in plain convolutions:
       detect   : per level  box logits [1,H,W,4*reg_max] and class logits [1,H,W,nc]
       classify : class logits [1,nc] (softmax done on the MCU)
     Box decoding (DFL + anchors), sigmoid and NMS run on the CM55 in C.
     This keeps every layer on the NPU and avoids squeezing boxes and scores
     into one int8 tensor.
     C2f/C3k2 blocks get their first 1x1 conv split in two (same maths) so the
     converter does not insert NCHW<->NHWC TRANSPOSE ops the NPU cannot run.
  3. torch -> ONNX -> onnx2tf full-integer quantisation (int8 in, int8 out)
     using calibration images preprocessed exactly as the firmware does
     (same integer box-filter resize as proj_cm55/vision/vision_pre.c); any
     TRANSPOSE pairs left around CONCAT ops are folded away afterwards.
  4. Vela 4.2 (same major version Infineon's ML tools use with ml-tflite-micro 3.x)
     for ethos-u55-128.
  5. Write proj_cm55/vision/models/model_<slot>.c with the Vela tflite, the
     quantisation parameters, output layout and class names.

Licence note: Ultralytics code and the YOLOv8/YOLO11 weights are AGPL-3.0;
a firmware image that embeds them inherits that when distributed.

Requirements (tested on Python 3.13, Linux; see requirements.txt):
    pip install ultralytics onnx onnxslim onnx2tf tensorflow tf_keras \
                onnx_graphsurgeon sng4onnx ai-edge-litert
    pip install "ethos-u-vela==4.2.0"     # may live in its own venv, see --vela
"""
from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import types
import urllib.request
import zipfile
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
DEFAULT_OUT = REPO / "proj_cm55" / "vision" / "models"
VELA_INI = HERE / "pse84_vela.ini"
COCO128_URL = "https://github.com/ultralytics/assets/releases/download/v0.0.0/coco128.zip"

DEFAULT_IMGSZ = {"detect": (256, 192), "classify": (160, 160)}
MAX_INPUT_W, MAX_INPUT_H = 320, 320   # must match VISION_MAX_IN_W/H in vision_model.h
LETTERBOX_FILL = 114                  # ultralytics letterbox grey


# --------------------------------------------------------------------------------------
# Preprocessing: identical (bit for bit) to proj_cm55/vision/vision_pre.c
# --------------------------------------------------------------------------------------
def letterbox_params(src_w, src_h, dst_w, dst_h):
    """Scale factor, new size and padding used by the firmware (integer maths)."""
    s = min(dst_w / src_w, dst_h / src_h)
    nw, nh = max(1, int(src_w * s + 0.5)), max(1, int(src_h * s + 0.5))
    nw, nh = min(nw, dst_w), min(nh, dst_h)
    px, py = (dst_w - nw) // 2, (dst_h - nh) // 2
    return nw, nh, px, py


def resize_nearest(img, nw, nh):
    h, w = img.shape[:2]
    ys = (np.arange(nh) * h // nh).clip(0, h - 1)
    xs = (np.arange(nw) * w // nw).clip(0, w - 1)
    return img[ys][:, xs]


def area_table(dst: int, src: int):
    """Same Q8 box-filter taps as area_table() in proj_cm55/vision/vision_pre.c."""
    r = src / dst
    taps = []
    for i in range(dst):
        a0, a1 = i * r, (i + 1) * r
        s0 = int(a0)
        wf = []
        s = s0
        while s < src and s < a1 and len(wf) < 8:
            lo = a0 if a0 > s else float(s)
            hi = a1 if a1 < s + 1 else float(s + 1)
            wf.append((hi - lo) / r)
            s += 1
        if not wf:
            s0, wf = src - 1, [1.0]
        w = [int(v * 256.0) for v in wf]
        frac = [v * 256.0 - q for v, q in zip(wf, w)]
        while sum(w) < 256:
            best = 0
            for k in range(1, len(w)):
                if frac[k] > frac[best]:
                    best = k
            w[best] += 1
            frac[best] = -1.0
        taps.append((s0, w))
    return taps


def area_resize(img: np.ndarray, nw: int, nh: int) -> np.ndarray:
    """uint8 HxWx3 -> nh x nw x 3 with the firmware's integer box filter."""
    h, w = img.shape[:2]
    tx, ty = area_table(nw, w), area_table(nh, h)
    mx = np.zeros((nw, w), np.uint32)
    for i, (s0, wt) in enumerate(tx):
        mx[i, s0:s0 + len(wt)] = wt
    my = np.zeros((nh, h), np.uint32)
    for i, (s0, wt) in enumerate(ty):
        my[i, s0:s0 + len(wt)] = wt
    src = img.astype(np.uint32)
    hor = np.einsum("xw,hwc->hxc", mx, src, dtype=np.uint64)      # rows x nw x 3
    acc = np.einsum("yh,hxc->yxc", my.astype(np.uint64), hor, dtype=np.uint64)
    return ((acc + 32768) >> 16).astype(np.uint8)


def preprocess(img_rgb: np.ndarray, task: str, dst_w: int, dst_h: int) -> np.ndarray:
    """uint8 HxWx3 RGB -> uint8 dst_h x dst_w x 3, as the firmware does it."""
    h, w = img_rgb.shape[:2]
    if task == "classify":
        side = min(w, h)
        x0, y0 = (w - side) // 2, (h - side) // 2
        crop = img_rgb[y0:y0 + side, x0:x0 + side]
        return area_resize(crop, dst_w, dst_h)
    nw, nh, px, py = letterbox_params(w, h, dst_w, dst_h)
    out = np.full((dst_h, dst_w, 3), LETTERBOX_FILL, np.uint8)
    out[py:py + nh, px:px + nw] = area_resize(img_rgb, nw, nh)
    return out


def rgb565_roundtrip(img):
    """The camera delivers RGB565; drop the same low bits the sensor never sends."""
    r = (img[..., 0] >> 3) << 3
    g = (img[..., 1] >> 2) << 2
    b = (img[..., 2] >> 3) << 3
    out = np.stack([r | (r >> 5), g | (g >> 6), b | (b >> 5)], -1)
    return out.astype(np.uint8)


def load_images(folder: Path, limit: int):
    from PIL import Image
    exts = {".jpg", ".jpeg", ".png", ".bmp"}
    files = sorted(p for p in folder.rglob("*") if p.suffix.lower() in exts)[:limit]
    if not files:
        raise SystemExit(f"no images found in {folder}")
    for p in files:
        yield np.asarray(Image.open(p).convert("RGB"))


def default_calib_dir(cache: Path) -> Path:
    d = cache / "coco128"
    if d.exists():
        return d
    cache.mkdir(parents=True, exist_ok=True)
    zp = cache / "coco128.zip"
    print(f"[calib] downloading {COCO128_URL}")
    urllib.request.urlretrieve(COCO128_URL, zp)
    with zipfile.ZipFile(zp) as z:
        z.extractall(cache)
    return d


def build_calib(folder: Path, task: str, w: int, h: int, n: int) -> np.ndarray:
    """Calibration tensor N x H x W x 3 float32 in 0..1. Images are first shrunk to
    the camera's 320x240 framing (centre crop to 4:3) so statistics match the board."""
    batch = []
    for img in load_images(folder, n):
        ih, iw = img.shape[:2]
        if iw * 3 > ih * 4:          # too wide: crop width
            cw = ih * 4 // 3
            img = img[:, (iw - cw) // 2:(iw - cw) // 2 + cw]
        else:
            ch = iw * 3 // 4
            img = img[(ih - ch) // 2:(ih - ch) // 2 + ch]
        cam = rgb565_roundtrip(area_resize(img, 320, 240))
        batch.append(preprocess(cam, task, w, h))
        if len(batch) < n:           # mirrored copy: cheap augmentation
            batch.append(batch[-1][:, ::-1].copy())
    arr = np.stack(batch[:n]).astype(np.float32) / 255.0
    print(f"[calib] {arr.shape[0]} images -> {arr.shape}")
    return arr


# --------------------------------------------------------------------------------------
# Torch side
# --------------------------------------------------------------------------------------
def split_c2f(model):
    """C2f / C3k2 blocks do cv1 -> chunk(2) -> bottlenecks -> concat. onnx2tf turns the
    chunk + residual Add + Concat pattern into NCHW<->NHWC TRANSPOSE ops that the
    Ethos-U55 cannot run. Splitting cv1 into two half-width 1x1 convolutions gives the
    same maths without the slice, so the whole block stays NHWC and on the NPU."""
    import copy
    import torch

    n = 0
    for m in model.modules():
        if type(m).__name__ not in ("C2f", "C3k2") or not hasattr(m, "cv1") or hasattr(m, "cv1a"):
            continue
        conv = m.cv1.conv
        half = conv.out_channels // 2
        a, b = copy.deepcopy(m.cv1), copy.deepcopy(m.cv1)
        for dst, sl in ((a, slice(0, half)), (b, slice(half, 2 * half))):
            c = dst.conv
            new = torch.nn.Conv2d(c.in_channels, half, c.kernel_size, c.stride, c.padding,
                                  c.dilation, c.groups, bias=c.bias is not None or hasattr(dst, "bn"))
            new.weight.data = c.weight.data[sl].clone()
            if c.bias is not None:
                new.bias.data = c.bias.data[sl].clone()
            dst.conv = new
            if hasattr(dst, "bn"):  # not fused: slice the BN too
                bn = dst.bn
                nb = torch.nn.BatchNorm2d(half, eps=bn.eps, momentum=bn.momentum)
                for k in ("weight", "bias", "running_mean", "running_var"):
                    getattr(nb, k).data = getattr(bn, k).data[sl].clone()
                dst.bn = nb.eval()
        m.cv1a, m.cv1b = a, b

        def fwd(self, x):
            y = [self.cv1a(x), self.cv1b(x)]
            y.extend(mm(y[-1]) for mm in self.m)
            return self.cv2(torch.cat(y, 1))

        m.forward = types.MethodType(fwd, m)
        n += 1
    return n


def patch_head(model, task):
    """Make the last module return raw head tensors. Returns metadata dict."""
    import torch

    head = model.model[-1]
    meta = {}
    if task == "detect":
        if not hasattr(head, "nl") or not hasattr(head, "reg_max"):
            raise SystemExit("unsupported detection head (need ultralytics Detect)")
        if type(head).__name__ not in ("Detect", "v10Detect", "YOLOEDetect"):
            print(f"[warn] head is {type(head).__name__}; only the box+class branch is exported")
        hs = getattr(head, "one2many", None)
        if isinstance(hs, dict):
            box_head, cls_head = hs["box_head"], hs["cls_head"]
        else:
            box_head, cls_head = head.cv2, head.cv3
        nl = head.nl

        def fwd(self, x):
            out = []
            for i in range(nl):
                out.append(box_head[i](x[i]))
                out.append(cls_head[i](x[i]))
            return out

        head.forward = types.MethodType(fwd, head)
        meta.update(reg_max=int(head.reg_max), nc=int(head.nc),
                    strides=[int(s) for s in head.stride.tolist()])
    elif task == "classify":
        if not all(hasattr(head, a) for a in ("conv", "pool", "linear")):
            raise SystemExit("unsupported classification head (need ultralytics Classify)")

        def fwd(self, x):
            if isinstance(x, list):
                x = torch.cat(x, 1)
            return self.linear(self.drop(self.pool(self.conv(x)).flatten(1)))

        head.forward = types.MethodType(fwd, head)
        meta.update(nc=int(head.linear.out_features))
    else:
        raise SystemExit(f"task '{task}' is not supported (detect / classify only)")
    return meta


def export_onnx(pt: Path, w: int, h: int, onnx_path: Path):
    import torch
    from ultralytics import YOLO

    y = YOLO(str(pt))
    task = y.task
    names = y.names if isinstance(y.names, dict) else dict(enumerate(y.names))
    model = y.model.float().eval()
    try:
        model = model.fuse(verbose=False)
    except TypeError:
        model = model.fuse()
    for p in model.parameters():
        p.requires_grad_(False)
    meta = patch_head(model, task)
    probe = torch.rand(1, 3, h, w)
    with torch.no_grad():
        before = model(probe)
    n_split = split_c2f(model)
    if n_split:
        with torch.no_grad():
            after = model(probe)
        b_ = before if isinstance(before, (list, tuple)) else [before]
        a_ = after if isinstance(after, (list, tuple)) else [after]
        err = max(float((x - y).abs().max()) for x, y in zip(a_, b_))
        print(f"[torch] split cv1 in {n_split} C2f/C3k2 blocks (keeps them on the NPU), max diff {err:.2e}")
        if err > 1e-3:
            raise SystemExit("C2f split changed the network output")
    if task == "detect":
        for s in meta["strides"]:
            if w % s or h % s:
                raise SystemExit(f"imgsz {w}x{h} must be a multiple of stride {s}")

    class Wrap(torch.nn.Module):
        def __init__(self, m):
            super().__init__()
            self.m = m

        def forward(self, x):
            y_ = self.m(x)
            return tuple(y_) if isinstance(y_, (list, tuple)) else y_

    wrap = Wrap(model).eval()
    dummy = torch.zeros(1, 3, h, w)
    with torch.no_grad():
        ref = wrap(dummy)
    kw = dict(opset_version=17, input_names=["images"], do_constant_folding=True)
    try:
        torch.onnx.export(wrap, dummy, str(onnx_path), dynamo=False, **kw)
    except TypeError:
        torch.onnx.export(wrap, dummy, str(onnx_path), **kw)
    try:
        import onnx
        import onnxslim
        onnx.save(onnxslim.slim(onnx.load(str(onnx_path))), str(onnx_path))
    except Exception as e:  # pragma: no cover
        print(f"[warn] onnxslim skipped: {e}")
    names_list = [str(names[i]) for i in range(len(names))]
    meta.update(task=task, names=names_list)
    outs = ref if isinstance(ref, tuple) else (ref,)
    meta["torch_out_shapes"] = [list(o.shape) for o in outs]
    return meta


# --------------------------------------------------------------------------------------
# TFLite side
# --------------------------------------------------------------------------------------
def onnx_to_int8_tflite(onnx_path: Path, calib: np.ndarray, work: Path) -> Path:
    npy = work / "calib.npy"
    np.save(npy, calib)
    out = work / "tf"
    cmd = [sys.executable, "-m", "onnx2tf", "-i", str(onnx_path), "-o", str(out),
           "-oiqt", "-qt", "per-channel", "-iqd", "int8", "-oqd", "int8",
           "-cind", "images", str(npy), "[[[[0.0,0.0,0.0]]]]", "[[[[1.0,1.0,1.0]]]]",
           "-tb", "tf_converter", "-n"]
    print("[onnx2tf]", " ".join(cmd[2:5]), "...")
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        print(r.stdout[-4000:])
        print(r.stderr[-4000:])
        raise SystemExit("onnx2tf failed")
    cands = sorted(out.glob("*_full_integer_quant.tflite"))
    if not cands:
        raise SystemExit(f"onnx2tf produced no full-integer model in {out}")
    return cands[0]


def fold_concat_transposes(src: Path, dst: Path) -> int:
    """onnx2tf sometimes concatenates residual branches in NCHW:
         T(0,3,1,2) x N -> CONCAT(axis=1) -> T(0,2,3,1)
    Vela cannot place those TRANSPOSEs on the NPU. Rewrite the pattern to a single
    CONCAT(axis=3) on the NHWC tensors. Returns the number of TRANSPOSE ops removed."""
    from tensorflow.lite.tools import flatbuffer_utils as fbu

    m = fbu.read_model(str(src))
    sg = m.subgraphs[0]
    code = lambda op: max(m.operatorCodes[op.opcodeIndex].builtinCode,  # noqa: E731
                          m.operatorCodes[op.opcodeIndex].deprecatedBuiltinCode)
    TRANSPOSE, CONCAT = 39, 2

    def perm(op):
        t = sg.tensors[op.inputs[1]]
        buf = m.buffers[t.buffer].data
        if buf is None:
            return None
        return list(np.frombuffer(bytes(bytearray(buf)), dtype=np.int32))

    producer, consumers = {}, {}
    for i, op in enumerate(sg.operators):
        for t in op.outputs:
            producer[int(t)] = i
        for t in op.inputs:
            if t >= 0:
                consumers.setdefault(int(t), []).append(i)
    graph_outs = set(int(t) for t in sg.outputs)
    drop = set()
    for ci, op in enumerate(sg.operators):
        if code(op) != CONCAT or op.builtinOptions.axis not in (1, -3):
            continue
        out_t = int(op.outputs[0])
        if len(sg.tensors[out_t].shape) != 4 or out_t in graph_outs:
            continue
        ins = []
        ok = True
        for t in op.inputs:
            pi = producer.get(int(t))
            if pi is None or code(sg.operators[pi]) != TRANSPOSE or perm(sg.operators[pi]) != [0, 3, 1, 2] \
                    or consumers.get(int(t), []) != [ci] or int(t) in graph_outs:
                ok = False
                break
            ins.append(pi)
        cons = consumers.get(out_t, [])
        if not ok or len(cons) != 1:
            continue
        fi = cons[0]
        if code(sg.operators[fi]) != TRANSPOSE or perm(sg.operators[fi]) != [0, 2, 3, 1]:
            continue
        op.inputs = np.array([sg.operators[pi].inputs[0] for pi in ins], dtype=np.int32)
        op.outputs = np.array([sg.operators[fi].outputs[0]], dtype=np.int32)
        op.builtinOptions.axis = 3
        drop.update(ins)
        drop.add(fi)
    sg.operators = [op for i, op in enumerate(sg.operators) if i not in drop]
    fbu.write_model(m, str(dst))
    return len(drop)


def same_outputs(a: Path, b: Path, shape) -> float:
    """Max abs difference (in int8 steps) between two int8 models on random input."""
    ia, ib = tflite_io(a), tflite_io(b)
    x = np.random.default_rng(0).integers(-128, 128, size=shape, dtype=np.int8)
    worst = 0
    for it in (ia, ib):
        it.set_tensor(it.get_input_details()[0]["index"], x)
        it.invoke()
    oa = {tuple(d["shape"]): ia.get_tensor(d["index"]) for d in ia.get_output_details()}
    for d in ib.get_output_details():
        y = ib.get_tensor(d["index"]).astype(np.int32)
        worst = max(worst, int(np.abs(y - oa[tuple(d["shape"])].astype(np.int32)).max()))
    return worst


def vela_output_names(path: Path):
    from tensorflow.lite.tools import flatbuffer_utils as fbu
    m = fbu.read_model(str(path))
    sg = m.subgraphs[0]
    out = []
    for i in sg.outputs:
        n = sg.tensors[i].name
        out.append(n.decode() if isinstance(n, (bytes, bytearray)) else str(n))
    return out


def tflite_io(path: Path):
    try:
        from ai_edge_litert.interpreter import Interpreter
    except ImportError:  # pragma: no cover
        from tensorflow.lite.python.interpreter import Interpreter
    it = Interpreter(model_path=str(path))
    it.allocate_tensors()
    return it


def find_vela(explicit: str | None) -> list[str]:
    if explicit:
        return [explicit]
    exe = shutil.which("vela")
    if exe:
        return [exe]
    return [sys.executable, "-m", "ethosu.vela"]


def run_vela(tfl: Path, work: Path, vela_cmd: list[str], mem_mode: str):
    out = work / "vela"
    out.mkdir(exist_ok=True)
    cmd = vela_cmd + [str(tfl), "--accelerator-config", "ethos-u55-128",
                      "--config", str(VELA_INI), "--system-config", "PSE84_U55",
                      "--memory-mode", mem_mode, "--optimise", "Performance",
                      "--output-dir", str(out), "--verbose-performance"]
    r = subprocess.run(cmd, capture_output=True, text=True)
    log = r.stdout + r.stderr
    (work / "vela.log").write_text(log)
    if r.returncode != 0:
        print(log[-4000:])
        raise SystemExit("vela failed")
    vt = out / (tfl.stem + "_vela.tflite")
    ver = subprocess.run(vela_cmd + ["--version"], capture_output=True, text=True).stdout.strip()
    stats = {"vela_version": ver}
    import csv
    summ = sorted(out.glob(tfl.stem + "_summary_*.csv"))
    if summ:
        row = next(csv.DictReader(summ[0].open()))
        for key, col, mul in (("infer_ms", "inference_time", 1000.0), ("sram_kib", "sram_memory_used", 1.0),
                              ("flash_kib", "off_chip_flash_memory_used", 1.0), ("macs", "nn_macs", 1.0),
                              ("npu_cycles", "cycles_npu", 1.0)):
            try:
                stats[key] = float(row[col]) * mul
            except (KeyError, ValueError):
                pass
    m = re.search(r"CPU operators = (\d+).*\n.*NPU operators = (\d+)", log)
    if m:
        stats["cpu_ops"], stats["npu_ops"] = float(m.group(1)), float(m.group(2))
        stats["total_ops"] = stats["cpu_ops"] + stats["npu_ops"]
    cpu = re.findall(r"Warning: Unsupported TensorFlow Lite semantics for (\w+)", log)
    cpu += re.findall(r"(\w+) '.*' is not supported on the NPU", log)
    stats["cpu_op_types"] = sorted(set(cpu))
    return vt, stats, log


# --------------------------------------------------------------------------------------
# C emission
# --------------------------------------------------------------------------------------
def c_str(s: str) -> str:
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def describe_outputs(it, meta, w, h):
    """Map TFLite outputs to (kind, stride, H, W, C, scale, zp)."""
    outs = []
    for d in it.get_output_details():
        shp = [int(v) for v in d["shape"]]
        sc, zp = d["quantization"]
        if d["dtype"] != np.int8:
            raise SystemExit(f"output {d['name']} is {d['dtype']}, expected int8")
        outs.append(dict(index=d["index"], shape=shp, scale=float(sc), zp=int(zp)))
    if meta["task"] == "classify":
        if len(outs) != 1 or outs[0]["shape"][-1] != meta["nc"]:
            raise SystemExit(f"unexpected classifier outputs {[o['shape'] for o in outs]}")
        o = outs[0]
        o.update(kind="VISION_OUT_CLS", stride=0, h=1, w=1, c=meta["nc"])
        return outs
    nbox = 4 * meta["reg_max"]
    for o in outs:
        if len(o["shape"]) != 4:
            raise SystemExit(f"detector output must be NHWC 4-D, got {o['shape']}")
        _, oh, ow, oc = o["shape"]
        stride = w // ow
        if stride not in meta["strides"] or h // oh != stride:
            raise SystemExit(f"cannot map output {o['shape']} to a stride")
        if oc == nbox and oc != meta["nc"]:
            kind = "VISION_OUT_BOX"
        elif oc == meta["nc"]:
            kind = "VISION_OUT_CLS"
        else:
            raise SystemExit(f"output channels {oc} match neither box ({nbox}) nor nc")
        o.update(kind=kind, stride=stride, h=oh, w=ow, c=oc)
    outs.sort(key=lambda o: (o["stride"], o["kind"] != "VISION_OUT_BOX"))
    return outs


def emit_c(path: Path, slot: str, name: str, meta, blob: bytes, inp, outs, arena, stats, w, h):
    sym = f"vision_model_{slot}"
    task = "VISION_TASK_DETECT" if meta["task"] == "detect" else "VISION_TASK_CLASSIFY"
    lines = []
    a = lines.append
    a("/* Generated by tools/vision/pt2fw.py - do not edit.")
    a(f" * source model : {name}")
    a(f" * task         : {meta['task']}, {meta['nc']} classes, input {w}x{h} RGB int8")
    a(f" * vela         : {stats.get('vela_version', '?')}, ethos-u55-128, "
      f"{int(stats.get('npu_ops', 0))}/{int(stats.get('total_ops', 0))} ops on NPU")
    if "infer_ms" in stats:
        a(f" * vela estimate: {stats['infer_ms']:.1f} ms per inference (weights streamed from QSPI flash)")
    a(" */")
    a('#include "vision_model.h"')
    a("")
    a(f"#define BIN_LEN ({len(blob)}u)")
    a("")
    a("VISION_MODEL_PLACEMENT")
    a("static const uint8_t s_bin[BIN_LEN] __attribute__((aligned(16))) = {")
    for i in range(0, len(blob), 20):
        a("    " + ",".join(f"0x{b:02x}" for b in blob[i:i + 20]) + ",")
    a("};")
    a("")
    a("static const char *const s_labels[] = {")
    for n in meta["names"]:
        a(f"    {c_str(n)},")
    a("};")
    a("")
    a("static const vision_out_desc_t s_outs[] = {")
    for o in outs:
        a(f"    {{ {o['kind']}, {o['stride']}u, {o['h']}u, {o['w']}u, {o['c']}u, "
          f"{o['scale']:.9g}f, {o['zp']} }},")
    a("};")
    a("")
    a(f"const vision_model_desc_t {sym} = {{")
    a(f"    .name       = {c_str(name)},")
    a(f"    .task       = {task},")
    a("    .bin        = s_bin,")
    a("    .bin_len    = BIN_LEN,")
    a(f"    .arena_size = {arena}u,")
    a(f"    .in_w       = {w}u,")
    a(f"    .in_h       = {h}u,")
    a(f"    .in_scale   = {inp['scale']:.9g}f,")
    a(f"    .in_zp      = {inp['zp']},")
    a(f"    .reg_max    = {meta.get('reg_max', 0)}u,")
    a(f"    .n_classes  = {meta['nc']}u,")
    a("    .labels     = s_labels,")
    a(f"    .n_outs     = {len(outs)}u,")
    a("    .outs       = s_outs,")
    a(f"    .est_ms     = {stats.get('infer_ms', 0.0):.2f}f,")
    a("};")
    path.write_text("\n".join(lines) + "\n")


# --------------------------------------------------------------------------------------
def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("pt", type=Path, help="ultralytics checkpoint (*.pt)")
    ap.add_argument("--slot", choices=["det", "cls"], help="firmware slot (default: from the model task)")
    ap.add_argument("--imgsz", nargs=2, type=int, metavar=("W", "H"),
                    help="network input size (default det 256 192, cls 160 160)")
    ap.add_argument("--calib", type=Path, help="folder of calibration images (default: coco128)")
    ap.add_argument("--calib-count", type=int, default=128)
    ap.add_argument("--out", type=Path, default=DEFAULT_OUT, help="where model_<slot>.c goes")
    ap.add_argument("--name", help="display name (default: file stem)")
    ap.add_argument("--vela", help="path to a vela executable (default: 'vela' on PATH)")
    ap.add_argument("--memory-mode", default="Shared_Sram", help="Vela memory mode for the estimate")
    ap.add_argument("--keep", type=Path, help="keep intermediate files in this folder")
    ap.add_argument("--cache", type=Path, default=Path.home() / ".cache" / "cuee-vision")
    args = ap.parse_args()

    if not args.pt.exists():
        raise SystemExit(f"{args.pt} not found")
    work = Path(tempfile.mkdtemp(prefix="pt2fw_")) if not args.keep else args.keep
    work.mkdir(parents=True, exist_ok=True)

    # Peek at the task first so the default image size can follow it.
    from ultralytics import YOLO
    task = YOLO(str(args.pt)).task
    w, h = args.imgsz or DEFAULT_IMGSZ.get(task, (256, 192))
    if w > MAX_INPUT_W or h > MAX_INPUT_H:
        raise SystemExit(f"input {w}x{h} exceeds firmware limit {MAX_INPUT_W}x{MAX_INPUT_H}")
    slot = args.slot or ("det" if task == "detect" else "cls")
    name = args.name or args.pt.stem

    onnx_path = work / "model.onnx"
    meta = export_onnx(args.pt, w, h, onnx_path)
    print(f"[torch] {meta['task']} nc={meta['nc']} outs={meta['torch_out_shapes']}")
    if (slot == "det") != (meta["task"] == "detect"):
        raise SystemExit(f"slot '{slot}' does not match task '{meta['task']}'")

    calib_dir = args.calib or default_calib_dir(args.cache)
    calib = build_calib(calib_dir, meta["task"], w, h, args.calib_count)
    tfl = onnx_to_int8_tflite(onnx_path, calib, work)
    folded = work / "model_int8_nhwc.tflite"
    n_fold = fold_concat_transposes(tfl, folded)
    if n_fold:
        diff = same_outputs(tfl, folded, (1, h, w, 3))
        print(f"[tflite] removed {n_fold} layout TRANSPOSE ops, output diff {diff} LSB")
        if diff > 1:
            raise SystemExit("transpose folding changed the model output")
        tfl = folded

    it = tflite_io(tfl)
    ind = it.get_input_details()
    if len(ind) != 1 or ind[0]["dtype"] != np.int8 or list(ind[0]["shape"]) != [1, h, w, 3]:
        raise SystemExit(f"unexpected input {ind}")
    isc, izp = ind[0]["quantization"]
    inp = dict(scale=float(isc), zp=int(izp))
    outs = describe_outputs(it, meta, w, h)
    names = {d["index"]: d["name"] for d in it.get_output_details()}
    for o in outs:
        o["name"] = names[o["index"]]

    vt, stats, _ = run_vela(tfl, work, find_vela(args.vela), args.memory_mode)
    blob = vt.read_bytes()
    # Arena: Vela scratch + TFLM bookkeeping (+ input/output if they live outside scratch).
    arena = int(stats.get("sram_kib", 512) * 1024) + 64 * 1024
    arena = (arena + 1023) // 1024 * 1024

    # The firmware addresses outputs by their position in the *Vela* model, so
    # order the descriptors the way Vela's subgraph lists its outputs.
    vela_names = vela_output_names(vt)
    by_name = {o["name"]: o for o in outs}
    if sorted(vela_names) != sorted(by_name):
        raise SystemExit(f"Vela outputs {vela_names} do not match {list(by_name)}")
    outs_fw = [by_name[n] for n in vela_names]

    args.out.mkdir(parents=True, exist_ok=True)
    cpath = args.out / f"model_{slot}.c"
    emit_c(cpath, slot, name, meta, blob, inp, outs_fw, arena, stats, w, h)
    shutil.copy(tfl, work / f"model_{slot}_int8.tflite")

    report = dict(model=name, task=meta["task"], slot=slot, input=[w, h], classes=meta["nc"],
                  int8_tflite_bytes=tfl.stat().st_size, vela_bytes=len(blob), arena=arena,
                  input_quant=inp, outputs=[{k: o[k] for k in ("kind", "stride", "h", "w", "c", "scale", "zp")}
                                            for o in outs_fw], vela=stats)
    (args.out / f"model_{slot}.json").write_text(json.dumps(report, indent=2))
    print(json.dumps(report, indent=2))
    print(f"\n-> {cpath}  ({len(blob) / 1024:.0f} KiB model, arena {arena / 1024:.0f} KiB)")
    if stats.get("cpu_ops"):
        print(f"[note] {int(stats['cpu_ops'])} op(s) fall back to the CM55: {stats['cpu_op_types']}")
    if not args.keep:
        shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    main()
