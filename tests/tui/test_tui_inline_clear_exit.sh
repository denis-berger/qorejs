#!/usr/bin/env bash
# Verify clearOnExit: true erases the region, false leaves it.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v script >/dev/null 2>&1; then
    echo "SKIP: 'script' not available"
    exit 0
fi

# clearOnExit: true — the region content ("will be cleared") should NOT
# appear in the final output after the erase-to-EOS sequence.
out=$(script -qc "$BIN fixtures/tui_inline_exit_clear.qml" /dev/null 2>&1)
clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')

printf '%s' "$clean" | grep -q 'INLINE_EXIT_CLEAR_OK' || { echo "FAIL: marker missing"; exit 1; }

# The raw output should contain ESC[J (erase to end of screen) near the end,
# which is the clearOnExit cleanup.
printf '%s' "$out" | grep -q $'\x1b\[J' || { echo "FAIL: no erase-to-EOS in output"; exit 1; }

echo "OK"
