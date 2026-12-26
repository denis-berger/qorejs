#!/usr/bin/env bash
# requires: network
# InlineRegion over a StreamTty (terminal-abstraction §7.5) + the connect-time
# size race (§7.6): the region allocation must reach the peer even though it
# is written before the socket connects; handshake + resize in one write must
# settle on the resize; log() lands in the peer's scrollback; no alt screen.
# See fixtures/tui-streamtty-inline.qml.
set -u
cd "$(dirname "$0")"
. ./script.sh
BIN="${QOREJS_BIN:-../../build/qorejs}"

out=$(script -qc "$BIN fixtures/tui-streamtty-inline.qml" /dev/null 2>&1)
clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')

printf '%s' "$clean" | grep -q 'STREAMTTY_INLINE_OK' || { echo "FAIL: STREAMTTY_INLINE_OK missing"; echo "--- output ---"; echo "$clean"; exit 1; }
printf '%s' "$clean" | grep -q 'FAIL'                && { echo "FAIL: assertion failed (see above)"; echo "--- output ---"; echo "$clean"; exit 1; }

echo "OK"
