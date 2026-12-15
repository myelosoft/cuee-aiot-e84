#!/usr/bin/env bash
# Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
# SPDX-License-Identifier: Apache-2.0
# One-time setup: fetch libraries for all three cores, then patch them.
# Safe to run again (getlibs only fetches what is missing, patches skip
# themselves when already applied).
#
#   ./tools/setup.sh
set -euo pipefail
APP="$(cd "$(dirname "$0")/.." && pwd)"
cd "$APP"
for p in proj_cm33_s proj_cm33_ns proj_cm55; do
  echo "=== make getlibs in $p ==="
  (cd "$p" && make getlibs)
done
echo "=== applying library patches ==="
./tools/apply_patches.sh
echo
echo "Setup done. Next:  make build -j8   then   make program"
