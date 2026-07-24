#!/usr/bin/env bash
# StreamTty in-band resize (§7.1): a Screen backed by a TcpSocket (ttyDevice)
# shows columns x rows; the loopback client handshakes at 30x10 then sends a
# RESIZE frame to 50x15 and asserts the Screen re-renders at the new size.
# Covers the handshake-size-honored + resize-frame -> sizeChanged relay path.
# See fixtures/tui-streamtty-resize.qml.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v script >/dev/null 2>&1; then
    echo "SKIP: 'script' not available"
    exit 0
fi

out=$(script -qc "$BIN fixtures/tui-streamtty-resize.qml" /dev/null 2>&1)
clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')

printf '%s' "$clean" | grep -q 'STREAMTTY_RESIZE_OK' || { echo "FAIL: STREAMTTY_RESIZE_OK missing"; echo "--- output ---"; echo "$clean"; exit 1; }
printf '%s' "$clean" | grep -q 'FAIL'                && { echo "FAIL: assertion failed (see above)"; echo "--- output ---"; echo "$clean"; exit 1; }

echo "OK"
