#!/usr/bin/env bash
# Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
# SPDX-License-Identifier: Apache-2.0
# Package a release: the flashable hex, ELF files for debugging, the Node-RED
# flow pack, the MQTT board simulator and checksums, in dist/.
#
#   ./tools/make_release.sh            # uses the build you already have
#   ./tools/make_release.sh --build    # make build -j first
#
# Output: dist/cuee-e84-v<version>/  and  dist/cuee-e84-v<version>.zip
set -euo pipefail
APP="$(cd "$(dirname "$0")/.." && pwd)"
cd "$APP"

if [[ "${1:-}" == "--build" ]]; then
  make build -j"$(nproc 2>/dev/null || echo 4)"
fi

VER="$(sed -n 's/^#define APP_FW_VERSION *"\(.*\)".*/\1/p' shared/include/app_shared.h)"
[[ -n "$VER" ]] || { echo "cannot read APP_FW_VERSION"; exit 1; }
HEX="build/app_combined.hex"
[[ -f "$HEX" ]] || { echo "$HEX not found: run 'make build -j8' (or this script with --build)"; exit 1; }

NAME="cuee-e84-v$VER"
OUT="dist/$NAME"
rm -rf "$OUT" "dist/$NAME.zip"
mkdir -p "$OUT/elf" "$OUT/node-red" "$OUT/tools"

cp "$HEX" "$OUT/$NAME.hex"
for p in proj_cm33_s proj_cm33_ns proj_cm55; do
  elf="$(ls -t "$p"/build/last_config/*.elf "$p"/build/*/*/*.elf 2>/dev/null | head -n1 || true)"
  if [[ -n "$elf" ]]; then
    cp "$elf" "$OUT/elf/$p.elf"
  else
    echo "note: no ELF found for $p (skipped)"
  fi
done
cp tools/node-red/*.json "$OUT/node-red/"
cp tools/mqtt_board_sim.py tools/ai/cuee_ai.py "$OUT/tools/"
cp README.md README.th.md LICENSE NOTICE CHANGELOG.md "$OUT/"
[[ -f docs/CREDITS.md ]] && cp docs/CREDITS.md "$OUT/"
mkdir -p "$OUT/docs"
[[ -f docs/CREDITS.md ]] && cp docs/CREDITS.md "$OUT/docs/"
cp docs/THIRD_PARTY_NOTICES.md docs/LICENSE-TESAIoT-Apache-2.0.txt "$OUT/docs/"
cp docs/THIRD_PARTY_NOTICES.md "$OUT/"
cp -r docs/en docs/th docs/images "$OUT/docs/"

GIT="$(git rev-parse --short HEAD 2>/dev/null || echo "no-git")"
cat > "$OUT/RELEASE.txt" <<EOF
AIoT PSoC Edge E84 by NKR ESID CUEE  v$VER
built $(date -u +%Y-%m-%dT%H:%M:%SZ)  source $GIT

Flash:  ModusToolbox Programmer -> open $NAME.hex -> Program
        (or from the source tree: make program)
After flashing, the board keeps Wi-Fi, MQTT, time and rules settings that are
already on its flash (LittleFS at QSPI 0x00C00000..0x04000000).

node-red/  import into Node-RED (Menu -> Import). The dashboard flow needs
           @flowfuse/node-red-dashboard.
tools/mqtt_board_sim.py  a fake board on MQTT for trying the flows.
docs/      user and developer guides in English (en) and Thai (th).
EOF

( cd "$OUT" && find . -type f ! -name SHA256SUMS -print0 | sort -z | xargs -0 sha256sum > SHA256SUMS )
if command -v zip >/dev/null 2>&1; then
  ( cd dist && zip -qr "$NAME.zip" "$NAME" )
else
  ( cd dist && python3 -m zipfile -c "$NAME.zip" "$NAME" )
fi
echo "release: $OUT  ($(du -sh "$OUT" | cut -f1))"
echo "zip:     dist/$NAME.zip"
cat "$OUT/SHA256SUMS"
