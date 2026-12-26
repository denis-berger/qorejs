#!/usr/bin/env bash
# An InlineRegion takes the messages of the process, but `Log` still gets them, and it takes
# no other handler away when it goes (review findings R12-7 and R12-8). Needs a terminal.
set -u
cd "$(dirname "$0")"
. ./script.sh
BIN="${QOREJS_BIN:-../../build/qorejs}"

out=$(script -qc "timeout --foreground 20 $BIN fixtures/tui-inline-log.js" /dev/null 2>&1 </dev/null | tr -d '\r')
want='RESULT ["one\n","two\n",["after","from the worker","while it is open"]]'
if ! grep -qF "$want" <<<"$out"; then
    echo "FAIL: want $want"
    echo "$out" | cat -v
    exit 1
fi
echo "OK"
