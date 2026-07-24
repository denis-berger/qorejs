#!/usr/bin/env bash
# StreamTty loopback: a Screen backed by a TcpSocket (ttyDevice) renders to a
# loopback TcpServer, which reads the ANSI and sends a keystroke back.
# Proves the ttyDevice swap + StreamTty (Slice 2) end-to-end — ANSI rung-1 out,
# keystrokes back. See fixtures/tui-streamtty.qml.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v script >/dev/null 2>&1; then
    echo "SKIP: 'script' not available"
    exit 0
fi

out=$(script -qc "$BIN fixtures/tui-streamtty.qml" /dev/null 2>&1)
clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')

printf '%s' "$clean" | grep -q 'STREAMTTY_OK' || { echo "FAIL: STREAMTTY_OK missing"; echo "--- output ---"; echo "$clean"; exit 1; }
printf '%s' "$clean" | grep -q 'FAIL'         && { echo "FAIL: assertion failed (see above)"; echo "--- output ---"; echo "$clean"; exit 1; }

echo "OK"
