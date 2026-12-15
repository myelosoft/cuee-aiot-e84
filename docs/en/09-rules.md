# 9. Automation rules (no code)

[Docs index](README.md) · [ภาษาไทย](../th/09-rules.md)

![Rules card](../images/web_rules.png)

Make the board act on its own when sensors meet a condition — chosen from lists on the web page, no code.
Rules run **on the board** every 250 ms, even with no Wi-Fi or PC, and are saved to flash.

**Create a rule:** web dashboard → **Automation rules** card → press an example (or choose your own) → **Add rule**.

## 9.1 Fields

| Field | Meaning |
|---|---|
| **IF** | Variable + comparison (`>` `<` `≥` `≤` `=` `≠`) + value. The current value is shown next to it |
| **AND IF** | Optional second condition; the rule fires only when both are true (e.g. hotter than 30 °C **and** someone there) |
| **FOR** | How many seconds the condition must stay true before acting (ignores noise) |
| **THEN / AND** | One or two actions when the rule becomes true |
| **WHEN IT ENDS** | Optional action when the condition becomes false again (e.g. LED off) |
| **repeat at most every** | Cool-down in seconds |

The card shows each rule’s live state: condition true/false, active, how many times it fired and when last.

## 9.2 Variables (42)

| Group | Variables (name used in the rule text) |
|---|---|
| Environment | `temp_c` (°C), `humidity_pct` (%), `pressure_hpa` (hPa) |
| Motion | `heading_deg`, `pitch_deg`, `roll_deg` (°), `accel_g` (total acceleration in g — detects “shake”) |
| Board | `pot1`–`pot4` (%), `sw5`, `sw6`, `cap_btn0`, `cap_btn1` (0/1), `cap_slider` |
| Radar, sound | `radar_presence` (0/1), `radar_motion`, `sound_dbfs` (dBFS) |
| Camera | `vision_top` (text, e.g. `person`), `vision_score` (%), `vision_objects` (count) |
| Edge AI | `ai_motion`, `ai_sound`, `ai_radar` (text = label), `ai_motion_score`, `ai_sound_score`, `ai_radar_score` (%) |
| Modbus | `mb1`–`mb8` (the first eight points, shown as “Modbus: <name>”) |
| Network | `rssi_dbm`, `mqtt_connected` (0/1) |
| Time | `hour`, `minute`, `weekday` (0 = Sunday) — need NTP time first; `uptime_s` |

A sensor that does not answer makes its condition **false**.

## 9.3 Actions (8)

| Action | Text name | Argument |
|---|---|---|
| LED | `led` | `i=0&on=1` · `i=1&toggle=1` |
| RGB matrix | `rgb` | `mode=0..4` (Manual, Pots, Compass, Radar, Sound) · `fill=0..7` |
| Message on the LCD | `toast` | Text, Thai allowed, may contain `{variable}` |
| Change LCD page | `page` | `0..5` (Home, Motion, Env, Board, Wi-Fi, Vision) |
| Send MQTT event | `mqtt` | Text, published to `<base>/event` |
| Start / stop camera + AI | `vision` | `enable=1&mode=detect` · `enable=0` |
| Calibrate compass | `compass` | — |
| Modbus write | `modbus` | `slave=1&addr=0x0101&value=2` · `fc=16&values=1,2,3` |

Messages can include live values: `Hot! {temp_c} °C` → “Hot! 31.2 °C”.

## 9.4 Examples on the card

Hot > 30 °C → LED + screen · someone there (radar) → screen + MQTT · camera sees a person → LED ·
shake the board → RGB compass · 18:00 every day → message · loud noise → blink LED ·
hot **and** someone there → LED 2 + MQTT.

## 9.5 Limits

- 16 rules; two conditions per rule, joined by AND (use two rules for OR).
- Action text up to 79 bytes (about 26 Thai characters); rule name up to 23 bytes.
- Rules **cannot** change Wi-Fi, MQTT, time or other rules (the same restriction as MQTT commands).

## 9.6 The rule text format (for developers)

Each rule is one line in form encoding. `GET /api/rules` returns all rules with live state and the variable list
with current values; `POST /api/rules` (body = plain text, one rule per line) replaces all rules. If any line is
wrong, the board names the line number and keeps the old rules.

```
name=Hot&if=temp_c&op=gt&v=30&if2=radar_presence&op2=eq&v2=1&hold=5&cool=60&a1=led&a1x=i%3D0%26on%3D1&a2=toast&a2x=Hot%20{temp_c}&e1=led&e1x=i%3D0%26on%3D0
```

| Key | Meaning |
|---|---|
| `name` | Rule name |
| `en` | `0` disables the rule (default enabled) |
| `if`, `op`, `v` | First condition: variable, `gt lt ge le eq ne`, value |
| `if2`, `op2`, `v2` | Optional second condition |
| `hold` | FOR, seconds |
| `cool` | Repeat at most every, seconds |
| `a1`, `a1x` · `a2`, `a2x` | Actions and their URL-encoded arguments |
| `e1`, `e1x` | WHEN IT ENDS action |

To add a variable or an action, see the [developer guide](13-developer-guide.md#134-adding-a-rule-variable-or-action).
