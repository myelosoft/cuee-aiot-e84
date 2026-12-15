# 11. Node-RED and PC tools

[Docs index](README.md) · [ภาษาไทย](../th/11-node-red-and-tools.md)

## 11.1 Node-RED flow pack

![Node-RED dashboard](../images/nodered_dashboard.png)

Ready-made flows in `tools/node-red/` (details in [`tools/node-red/README.md`](../../tools/node-red/README.md)):

| File | Needs | Contents |
|---|---|---|
| `cuee-e84-basic.json` | core nodes only | Telemetry/status/event/replies; someone arrives → Thai message on the LCD; camera sees a person → LED 1; too hot → alert; CSV logging (usable as ML training data); 7 command buttons; an 18:00 daily schedule |
| `cuee-e84-dashboard.json` | `@flowfuse/node-red-dashboard` (Dashboard 2.0) | Gauges, 1-hour charts, radar/camera, LED switches, RGB mode, type a message to the screen, calibrate/detect buttons, *On-board AI* group, a popup when a rule fires on the board |

**Use it:**

1. On the board: MQTT card → enable, choose a broker, keep *accept commands* on if Node-RED should control the board.
2. Node-RED → menu ☰ → **Import** → choose the `.json` file.
3. Double-click any MQTT node → edit the **MQTT broker (edit me)** config to the same broker as the board.
4. **Deploy.** The dashboard opens at `http://<node-red-host>:1880/dashboard`.

The flows subscribe to `cuee/+/…`, so they find a board on the default base topic without typing its ID (the first
board that sends telemetry becomes the target of commands). If you changed the base topic, edit `cuee/+` in the
MQTT-in nodes, or `BASE` in `gen_flows.py` and run `python3 gen_flows.py`.

Tested with Node-RED 5.0.10, Dashboard 2.0 v1.39.0, a local broker and the board simulator.

## 11.2 Board simulator (MQTT)

No board yet, or thirty students and ten boards? The simulator publishes the same topics and JSON as the firmware
and answers commands with the same rules (including refusing settings commands with 403).

```bash
pip install paho-mqtt
python3 tools/mqtt_board_sim.py                                  # test.mosquitto.org → cuee/e84-sim01/...
python3 tools/mqtt_board_sim.py --host 192.168.1.50 --id e84-lab01 --interval 2
python3 tools/mqtt_board_sim.py --host xxx.s1.eu.hivemq.cloud --port 8883 --tls --user me --password secret
```

Options: `--host`, `--port`, `--tls`, `--insecure`, `--user`, `--password`, `--id`, `--base`, `--interval`, `--tz`.

## 11.3 Dashboard mock server (HTTP)

Work on the web page without hardware:

```bash
python3 tools/dashboard_mock_server.py
# open http://127.0.0.1:8765/
```

It serves the page and answers every `/api/...` call with moving test data, including AI Studio and Modbus
simulations. After editing the page run `python3 tools/embed_web.py` and rebuild (see the
[developer guide](13-developer-guide.md#133-editing-the-web-page)).

## 11.4 Edge AI tool (Python)

`tools/ai/cuee_ai.py` — train, evaluate, deploy and capture outside the browser. See [Edge AI](06-edge-ai.md#65-going-further-in-python).

## 11.5 Vision model converter

`tools/vision/pt2fw.py` — Ultralytics `.pt` → int8 → Vela → `model_*.c`. See [Vision](05-vision.md#54-bring-your-own-model).

## 11.6 Release script

```bash
./tools/make_release.sh            # package the build you have
./tools/make_release.sh --build    # build first
```

Creates `dist/cuee-e84-v<version>/` and `dist/cuee-e84-v<version>.zip`: the flashable hex, ELF files of each core
for debugging, the Node-RED flows, the simulator and the AI tool, README files, credits and `SHA256SUMS`.
Flash the hex with the ModusToolbox Programmer, or use `make program` from source.

## 11.7 Project website

The website at **https://myelosoft.github.io/cuee-aiot-e84/** has three parts, all built from this repository by `tools/build_site.py`:

| Part | Source | Address |
|---|---|---|
| Landing page with the interactive board tour (Thai / English) | `site/index.html`, `site/assets/` | `/` |
| Live demo: the real dashboard page talking to a simulated board in the browser | `proj_cm33_ns/web/` + `site/demo/mock-api.js` | `/demo/` |
| Searchable docs site (Material for MkDocs) | `docs/` + `site/mkdocs.yml` | `/docs/th/`, `/docs/en/` |

```bash
pip install "mkdocs==1.6.1" "mkdocs-material==9.7.7"
python3 tools/build_site.py --serve      # build, then open http://127.0.0.1:8000/cuee-aiot-e84/
python3 tools/build_site.py --no-docs    # landing page and demo only, no extra packages
```

`.github/workflows/pages.yml` rebuilds and publishes the site on every push to `main` that touches the docs, the
site or the web page (one-time setup: *Settings → Pages → Source: GitHub Actions*). The docs build runs in strict
mode, so a broken link or anchor fails it. `site/demo/mock-api.js` mirrors `tools/dashboard_mock_server.py`: change
both when the API changes.

