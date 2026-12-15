#!/usr/bin/env bash
# Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
# SPDX-License-Identifier: Apache-2.0
# Apply the third-party fixes in patches/ to <workspace>/mtb_shared.
# Run once, after `make getlibs` has been run in all three projects.
#
#   ./tools/apply_patches.sh            (workspace = parent of this app)
#   ./tools/apply_patches.sh /path/to/workspace
#
# Patches (from the TESAIoT SDK, Apache-2.0):
#   mtb-dsl-pse8xxgp            bounded GPU wait + atomic IRQ flag clear (GFX)
#   lwip-network-interface-...  SoftAP DHCP stops advertising a DNS server
set -euo pipefail
APP="$(cd "$(dirname "$0")/.." && pwd)"
WS="${1:-$(cd "$APP/.." && pwd)}"
SHARED="$WS/mtb_shared"
[ -d "$SHARED" ] || { echo "no $SHARED - run 'make getlibs' in each proj_* first"; exit 1; }
cd "$SHARED"
for p in "$APP"/patches/*/*.patch; do
  if patch -p1 -F0 --forward --dry-run --silent < "$p" >/dev/null 2>&1; then
    patch -p1 -F0 --forward --silent < "$p" && echo "applied   $(basename "$p")"
  elif patch -p1 -F0 --reverse --dry-run --silent < "$p" >/dev/null 2>&1; then
    echo "present   $(basename "$p")"
  else
    echo "FAILED    $(basename "$p")  (library version differs?)"; exit 1
  fi
done
