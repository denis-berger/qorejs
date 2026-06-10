#!/usr/bin/env bash
# SPIKE (v0.11 Tier-2, Model B): canonical-host Button + appearance delegate.
# Proves binding-faithfulness (the SPIKE-2 failure), composability (author child
# beside chrome), and skin-swap (QML appearance reading the injected host).
# Uses script(1) for a PTY; the fixture writes results to stderr.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v script >/dev/null 2>&1; then
    echo "SKIP: 'script' not available"
    exit 0
fi

out=$(script -qc "$BIN fixtures/spike_modelb_button.qml" /dev/null 2>&1)
clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')

printf '%s' "$clean" | grep -q 'SPIKE_MODELB_OK' || { echo "FAIL: SPIKE_MODELB_OK missing"; echo "--- output ---"; echo "$clean"; exit 1; }
printf '%s' "$clean" | grep -q 'SPIKE FAIL'      && { echo "FAIL: assertion failed (see above)"; echo "--- output ---"; echo "$clean"; exit 1; }

echo "OK"
