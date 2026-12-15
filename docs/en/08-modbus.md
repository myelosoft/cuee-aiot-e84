# 8. Modbus RTU over RS-485

[Docs index](README.md) · [ภาษาไทย](../th/08-modbus.md)

![Modbus card](../images/web_modbus.png)

> **Status (v1.5.0):** PC-tested against a simulated bus, not yet tested with a real transceiver.
> See [Testing and status](14-testing-and-status.md).

The base board has an RS-485 transceiver (ISL3178, half duplex) on the E84’s SCB7. The firmware is a
**Modbus RTU master**: it can read and write industrial devices such as the XY-MD02 temperature/humidity
transmitter, power meters, PLCs and inverters — without the CAN transceiver, whose pins clash with the camera.

## 8.1 Wiring (XY-MD02 example)

| XY-MD02 | Connect to |
|---|---|
| A+ | **A** terminal of the RS-485 connector on the base board |
| B− | **B** terminal |
| VCC / GND | A separate **5–30 V DC** supply; join its GND to the board’s GND so the signal is stable |

Then set **SW14 → ON** (connects P17.5 = RE and P17.7 = DE to the transceiver). On long cables, fit a 120 Ω
resistor across A–B at the far end.

> ⚠️ **P17.5/P17.7 are also buttons SW6/SW5 and the camera’s RESET/PWDN.** While Modbus is enabled the firmware will
> not start the camera (the web page and the screen tell you), and SW5/SW6 read “not pressed”. Disable Modbus to use
> the camera. Pin data from the TESAIoT J7 documentation.

## 8.2 Using it

1. Web → **Modbus RTU** card → press **+ XY-MD02**. This adds two points — `temp` = input register 0x0001 × 0.1 and
   `humidity` = 0x0002 × 0.1 — sets the port to 9600 8N1 and enables Modbus. Values appear within 2 seconds.
2. The status line shows **echo ok (SW14 ON)** when the board hears its own frame back, which proves the
   transceiver works and SW14 is on. If it says *no echo*, check SW14 before anything else.
3. For other devices fill in name, slave, function (03 holding, 04 input, 01 coil, 02 discrete input), address
   (decimal or `0x..`), data type, scale, unit and poll period, then **Add point** (up to 16 points).

### Data types

| Type | Registers | Meaning |
|---|---|---|
| `u16` / `s16` | 1 | Unsigned / signed 16-bit |
| `u32` / `s32` / `f32` | 2 | 32-bit, high word first (big-endian words) |
| `u32sw` / `s32sw` / `f32sw` | 2 | 32-bit, **word-swapped** (low word first) — many meters use this |
| `bit` | — | Coils and discrete inputs (FC 01/02) |

Value shown = raw value × scale.

### Tools (open them on the card — good for teaching Modbus)

- **Single request:** FC 01/02/03/04 read, 05/06/16 write. Shows the frame sent and received in hex (CRC included)
  and a table of values (decimal, hex, signed).
- **Scan:** asks each slave in a range and lists those that answer (an exception reply also counts as “found”).
- **Traffic:** the last 12 frames, → sent / ← received, with timestamps.
- Error messages name the cause: no answer (timeout) / bad CRC (baud or parity mismatch, noise) / exception 1–6 /
  no echo (SW14).

## 8.3 Using the values

- **MQTT:** telemetry contains `"mb":{"temp":27.3,"humidity":61.2}`; a point with no fresh value is `null`.
- **Rules:** variables `mb1`–`mb8` are the first eight points (listed as “Modbus: <name>”), and the action
  **Modbus write** takes `slave=1&addr=0x0101&value=2` or `fc=16&values=1,2,3`.
- **Web API:** see below.

## 8.4 Web API and text formats

| Method | Path | Parameters | Result |
|---|---|---|---|
| GET | `/api/modbus` | — | Port, points with values, statistics, scan result, traffic |
| POST | `/api/modbus` | `en=0\|1 baud=9600 parity=N\|E\|O stop=1\|2 tmo=300 mqttw=0\|1` | Port settings (web only) |
| GET / POST | `/api/modbus/points` | body = one point per line | Point list (POST is web only) |
| POST | `/api/modbus/request` | `slave= fc= addr= count=` | One request; returns `tx`, `rx`, `values` |
| POST | `/api/modbus/write` | `slave= addr= value=` or `fc=16 values=1,2,3` | Write |
| POST | `/api/modbus/scan` | `from= to= fc= addr=` | Scan slaves (web only) |

Point line format (the same text is saved to flash as `mbpts`):

```
name=temp&slave=1&fc=4&addr=1&type=s16&scale=0.1&unit=°C&every=2
name=humidity&slave=1&fc=4&addr=2&type=u16&scale=0.1&unit=%25&every=2
```

`fc` defaults to 3, `type` to `u16`, `scale` to 1, `every` (seconds) to 2. Slave 1–247, address 0–65535.

## 8.5 Safety

Writing values to industrial equipment from the internet is risky, so:

- port, points and scans can be changed **only from the web page** on the LAN;
- writes are allowed from the web page and from rules;
- writes from MQTT (`cmd/modbus/write`) are refused unless *allow writes* (`mqttw=1`) is ticked.

## 8.6 Limits

Master only (not a slave), RTU only (no ASCII or Modbus TCP), not at the same time as the camera (shared pins),
one request per point (no request merging), values are not shown on the LCD (use the web page, MQTT or Node-RED).
The port borrows the clock divider of a general-purpose timer in the BSP that the firmware does not use.

## 8.7 Troubleshooting

| Symptom | Fix |
|---|---|
| `no echo: is SW14 ON?` | Set SW14 ON. If it persists, the transceiver has no power or is faulty |
| `no answer (timeout)` but echo is ok | Swap A/B; check baud/parity (XY-MD02 = 9600 8N1), slave ID (use Scan), device power |
| `bad CRC` | Baud/parity mismatch, or a long cable without a 120 Ω terminator |
| Exception 2 on an XY-MD02 | Some lots number registers from 0: try addresses 0/1 instead of 1/2 (use Single request) |
| Vision says “Modbus/RS-485 uses the camera’s P17.5/P17.7” | Disable Modbus on the Modbus card first |
