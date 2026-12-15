#!/usr/bin/env bash
# Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
# SPDX-License-Identifier: Apache-2.0
# Host (PC) tests for the CM33 services: rules, settings, time, API, command
# path. Needs gcc on Linux/macOS (or WSL / modus-shell with gcc). No board.
#
#   bash tests/host/run.sh
#
# Built with AddressSanitizer + UBSan, so memory errors fail the run too.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
APP="$(cd "$HERE/../.." && pwd)"
S="$APP/proj_cm33_ns"
OUT="${TMPDIR:-/tmp}/cuee_hosttest"
mkdir -p "$OUT"
CC="${CC:-gcc}"
SAN="-fsanitize=address,undefined -fno-omit-frame-pointer"
[[ "${NO_SAN:-0}" == "1" ]] && SAN=""
CF="-std=gnu11 -O1 -g -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -Wno-misleading-indentation
    $SAN -include $HERE/mock/hostshm.h -I$HERE/mock -I$S/services -I$S -I$APP/shared/include"

cd "$HERE"
$CC $CF -c "$S/services/api.c"        -o "$OUT/api.o"
$CC $CF -c "$S/services/time_sync.c"  -o "$OUT/time_sync.o"
$CC $CF -c "$S/services/cmd_router.c" -o "$OUT/cmd_router.o"
$CC $CF -c "$S/services/ai_link.c"    -o "$OUT/ai_link.o"
$CC $CF -c "$S/services/mb_proto.c"   -o "$OUT/mb_proto.o"
$CC $CF -I"$S/drivers" -c modbus_wrap.c -o "$OUT/modbus.o"
$CC $CF -I"$S/drivers" -c fake_rs485.c  -o "$OUT/fake_rs485.o"
$CC $CF -c settings_wrap.c            -o "$OUT/settings.o"
$CC $CF -c mocks.c                    -o "$OUT/mocks.o"
$CC $CF test_phase1.c "$OUT"/api.o "$OUT"/time_sync.o "$OUT"/cmd_router.o "$OUT"/ai_link.o "$OUT"/mb_proto.o "$OUT"/modbus.o "$OUT"/fake_rs485.o "$OUT"/settings.o "$OUT"/mocks.o \
    -lm -o "$OUT/test_phase1"

# CM55 AI engine (rings, capture, model load, inference)
$CC -std=gnu11 -O1 -g -Wall -Wextra -Wno-unused-parameter $SAN -DAPP_SHARED_HOST_TEST "-D__DMB()=__sync_synchronize()" \
    -DAPP_SHARED_ADDR="((uintptr_t)g_shm)" -DVIS_PREVIEW_ADDR="((uintptr_t)g_prev)" -DAI_XBUF_ADDR="((uintptr_t)g_xbuf)" \
    -include stdint.h -include stddef.h \
    -I"$HERE/mock55" -I"$HERE/mock" -I"$APP/shared/include" -I"$APP/proj_cm55/ai" -I"$APP/proj_cm55/audio" -I"$APP/proj_cm55/radar" \
    -include "$HERE/mock55/decl.h" \
    test_ai_engine.c "$APP/proj_cm55/ai/ai_dsp.c" "$APP/proj_cm55/ai/ai_model.c" -lm -o "$OUT/test_ai_engine"
"$OUT/test_ai_engine" | grep -v '^\[' || { echo "AI engine test FAILED"; exit 1; }

cd "$OUT"
set +e
TZ=UTC ./test_phase1 > log.txt 2>&1
rc=$?
set -e
grep -v '^\[' log.txt || true
[[ $rc -eq 0 ]] || { echo "FAILED (full log: $OUT/log.txt)"; exit $rc; }
python3 - <<'EOF' 2>/dev/null || true
import json, glob
for f in sorted(glob.glob('/tmp/p1_*.json')):
    json.load(open(f))
print('JSON outputs parse OK')
EOF

# board (C) vs browser (JS) vs Python AI maths - needs numpy and Node.js
if python3 -c "import numpy" 2>/dev/null && command -v node >/dev/null; then
  python3 "$HERE/ai_parity.py" | tail -n 1
else
  echo "(skipped AI parity: needs python3 numpy + node)"
fi
