# 6. Edge AI — AI Studio

[Docs index](README.md) · [ภาษาไทย](../th/06-edge-ai.md)

![AI Studio](../images/web_ai_studio.png)

Teach the board to recognise **gestures** (IMU), **sounds** (microphone) or **movement in front of the radar** by
showing it examples — the same idea as Edge Impulse, but entirely inside the board’s own web page:

- no cloud account, no Python install, no firmware rebuild;
- works with no internet at all, even on the board’s setup network (SoftAP).

## 6.1 The workflow (about 10 minutes)

1. Web dashboard → **AI Studio** card → choose the **Motion**, **Sound** or **Radar** tab.
2. **Collect.** Add at least two labels (press *use these* for a starter set such as `idle / wave / shake`).
   Press **● Record** (one sample) or **× 10** (ten in a row, 0.7 s apart). Hold the gesture or keep making the
   sound while it records. Aim for 10–20 samples per label. *show* plots a sample, ▶ plays recorded audio, and you
   can delete bad samples.
3. **Train.** Pick a network size and press *Train*. Training runs in the browser in 1–5 s and reports accuracy on
   a held-out 20 % plus a confusion matrix (rows = truth, columns = prediction).
4. **Test once** records one window and lets the browser’s copy of the model guess.
   **Deploy** sends the model to the board, saves it to flash and starts it immediately.
5. **On the board now** shows live probabilities for every label, straight from the board. The LCD Home page shows
   the result too.

The dataset is stored **in your browser** (IndexedDB — it survives closing the tab). *Export dataset* saves it as
`.json` and *Import* loads it on another computer. *Download .cai* saves the model file.

> Tips: always include an “idle” or “other” label, and record in realistic conditions (different angles, people,
> background noise). High training accuracy with poor live results means too few or too similar samples.

## 6.2 What the board computes

| Source | One sample | Features (identical on the board and in the browser) | Good for |
|---|---|---|---|
| Motion | 2 s of accelerometer + gyro at 50 Hz | Per axis: mean, std, min, max, change, zero-crossings, 0.5–5 Hz spectrum (96 values) | Wave, shake, tilt, walk, tap |
| Sound | 1 s at 16 kHz | Log-mel, 24 bands × 15 frames, plus per-band mean and max (408 values) | Clap, whistle, knock, machine noise, silence |
| Radar | 1 s of range profiles, 20 frames | Change per range bin over time + mean level (336 values) | Empty/occupied room, wave in front of the board, walking in/out |

The model is a small **dense neural network** (1–2 hidden layers, up to 8 labels). One model per source can be
loaded, so three can run at once. Each runs on the **CM55 CPU every 0.5 s** — not on the NPU, so Edge AI and Vision
run together. If the best probability is below the *sure enough at* threshold, the result is `?`.

## 6.3 Using the results

- **Automation rules:** variables `ai_motion`, `ai_sound`, `ai_radar` (text = label) and `ai_motion_score`,
  `ai_sound_score`, `ai_radar_score` (%). Example: IF *AI: motion* = `wave` FOR 1 s THEN LED 1 on.
  Use FOR to ignore a single wrong guess.
- **MQTT:** telemetry includes `ai_motion`, `ai_motion_score`, …; the topic `<base>/ai` publishes as soon as a
  result changes: `{"source":"motion","label":"wave","score":93,"time":"…"}`.
- **Home Assistant:** sensors *AI motion*, *AI sound*, *AI radar*.
- **Node-RED:** the dashboard flow has an *On-board AI* group.
- **LCD:** the Home page AI strip.
- **Web API:** see below.

## 6.4 Web API

| Method | Path | Parameters | Result |
|---|---|---|---|
| GET | `/api/ai` | — | Loaded models, labels, probabilities, compute time (`infer_us`), thresholds |
| POST | `/api/ai/capture` | `src=motion\|sound\|radar` | Waits for a fresh window and returns raw data (binary: float32 for motion/radar, int16 for sound) |
| POST | `/api/ai/model` | `src=` + body = `.cai` file (`application/octet-stream`, ≤ 128 KB) | Loads the model on the CM55 and saves it to flash |
| POST | `/api/ai/unload` | `src=` | Removes the model |
| POST | `/api/ai/threshold` | `src=&thr=0..100` | Minimum confidence |

## 6.5 Going further in Python

```bash
pip install numpy
python3 tools/ai/cuee_ai.py info   cuee-ai-motion.json                  # look at an exported dataset
python3 tools/ai/cuee_ai.py train  cuee-ai-motion.json -o gesture.cai --hidden 64,32 --epochs 120
python3 tools/ai/cuee_ai.py eval   gesture.cai cuee-ai-motion.json      # confusion matrix
python3 tools/ai/cuee_ai.py deploy gesture.cai --host 192.168.1.57
python3 tools/ai/cuee_ai.py capture sound --host 192.168.1.57 -o one.bin  # raw data from the board
```

- The `.cai` model format is documented in [`proj_cm55/ai/ai_model.h`](../../proj_cm55/ai/ai_model.h).
- Features are implemented three times — C on the board (`proj_cm55/ai/ai_dsp.c`), JavaScript in the browser
  (`proj_cm33_ns/web/ai_core.js`) and Python (`tools/ai/cuee_ai.py`) — and `python3 tests/host/ai_parity.py`
  proves they agree. **If you change a feature, change all three** and run the parity test.

## 6.6 Limits

- Small dense networks, not CNNs: good for gestures, short sounds and simple radar patterns; not high-quality
  keyword spotting.
- One model per source.
- The dataset lives in the browser, not on the board — clearing the browser cache deletes it. Export it.
- While *Record* runs, the web server answers other requests 1–2 s more slowly.
- Compute time on the real CM55 is not yet measured (estimated < 5 ms for sound, the heaviest; see `infer_us`).
