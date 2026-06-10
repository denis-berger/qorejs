#!/usr/bin/env bash
# Model B (v0.11 Tier-2): every one of the 9 visual widgets resolves a custom
# Skin appearance via the delegate path.  The fixture maps each widget name to a
# Component painting a distinct tag and asserts each tag appears in inspect().
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v script >/dev/null 2>&1; then
    echo "SKIP: 'script' not available"
    exit 0
fi

out=$(script -qc "$BIN fixtures/skin_modelb_widgets.qml" /dev/null 2>&1)
clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')

printf '%s' "$clean" | grep -q 'SKIN_WIDGETS_OK' || { echo "FAIL: SKIN_WIDGETS_OK missing"; echo "--- output ---"; echo "$clean"; exit 1; }
printf '%s' "$clean" | grep -q 'SKIN_WIDGETS FAIL' && { echo "FAIL: assertion failed (see above)"; echo "--- output ---"; echo "$clean"; exit 1; }

echo "OK"
