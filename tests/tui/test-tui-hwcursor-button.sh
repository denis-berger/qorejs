#!/usr/bin/env bash
# v0.8: Focused non-text widget hides cursor, no DECSCUSR.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v script >/dev/null 2>&1; then
    echo "SKIP: 'script' not available"
    exit 0
fi

out=$(script -qc "$BIN fixtures/tui-hwcursor-button.qml" /dev/null 2>&1)
clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\[[?]*[0-9; ]*[a-zA-Z]//g')

printf '%s' "$clean" | grep -q 'HWCURSOR_BUTTON_OK' || { echo "FAIL: HWCURSOR_BUTTON_OK missing"; echo "--- output ---"; echo "$clean"; exit 1; }
printf '%s' "$clean" | grep -q 'FAIL'       && { echo "FAIL: assertion failed (see above)"; echo "--- output ---"; echo "$clean"; exit 1; }

echo "OK"
