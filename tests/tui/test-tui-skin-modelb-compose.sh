#!/usr/bin/env bash
# Model B (v0.11 Tier-2): composability + internal-child hiding on the
# state-rich four (List/Table/Input/TextEdit).  Under a skin, the appearance
# child is hidden from the QML `children` list and author children flow beside
# the chrome.  inspect-based, run on a PTY.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v script >/dev/null 2>&1; then
    echo "SKIP: 'script' not available"
    exit 0
fi

out=$(script -qc "$BIN fixtures/skin-modelb-compose.qml" /dev/null 2>&1)
clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')

printf '%s' "$clean" | grep -q 'SKIN_COMPOSE_OK' || { echo "FAIL: SKIN_COMPOSE_OK missing"; echo "--- output ---"; echo "$clean"; exit 1; }
printf '%s' "$clean" | grep -q 'SKIN_COMPOSE FAIL' && { echo "FAIL: assertion failed (see above)"; echo "--- output ---"; echo "$clean"; exit 1; }

echo "OK"
