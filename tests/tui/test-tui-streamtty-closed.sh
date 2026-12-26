#!/usr/bin/env bash
# requires: network
# StreamTty closed() relay: a Screen over a TcpSocket, whose loopback server
# accepts then drops the connection. The host must surface it as Screen.onClosed
# (StreamTty readChannelFinished → TuiTerminal → Screen). One process; no pty
# (the transport is the socket, stdout is the piped HeadlessTty stand-in that
# gets swapped for a StreamTty). See fixtures/tui-streamtty-closed.qml.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

out=$("$BIN" fixtures/tui-streamtty-closed.qml 2>&1)

printf '%s' "$out" | grep -q 'STREAMTTY_CLOSED_OK' || { echo "FAIL: closed() relay missing"; echo "--- output ---"; echo "$out"; exit 1; }
printf '%s' "$out" | grep -q 'FAIL'                && { echo "FAIL: assertion failed (see above)"; echo "--- output ---"; echo "$out"; exit 1; }

echo "OK"
