#!/usr/bin/env bash
# requires: network
# fixtures/tui-streamtty-closed.qml: the other end closes.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

out=$("$BIN" fixtures/tui-streamtty-closed.qml 2>&1)

printf '%s' "$out" | grep -q 'STREAMTTY_CLOSED_OK' || { echo "FAIL: closed() relay missing"; echo "--- output ---"; echo "$out"; exit 1; }
printf '%s' "$out" | grep -q 'FAIL'                && { echo "FAIL: assertion failed (see above)"; echo "--- output ---"; echo "$out"; exit 1; }

echo "OK"
