#!/usr/bin/env bash
# TelnetTty loopback: a Screen with ttyProtocol "telnet" negotiates with a fake
# telnet client (TTYPE + NAWS), renders at the NAWS size, resizes on a second
# NAWS, and round-trips a plain keystroke. See fixtures/tui-telnet.qml.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v script >/dev/null 2>&1; then
    echo "SKIP: 'script' not available"
    exit 0
fi

out=$(script -qc "$BIN fixtures/tui-telnet.qml" /dev/null 2>&1)
clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')

printf '%s' "$clean" | grep -q 'TELNET_OK'  || { echo "FAIL: TELNET_OK missing"; echo "--- output ---"; echo "$clean"; exit 1; }
printf '%s' "$clean" | grep -q 'FAIL'       && { echo "FAIL: assertion failed (see above)"; echo "--- output ---"; echo "$clean"; exit 1; }

echo "OK"
