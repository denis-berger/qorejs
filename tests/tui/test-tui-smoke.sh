#!/usr/bin/env bash
# v0.7 milestone 1: Tui.Screen acquires/restores the terminal cleanly.
# Uses `script` to attach a PTY so the test doesn't depend on the harness
# being run from a terminal.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v script >/dev/null 2>&1; then
    echo "SKIP: 'script' not available"
    exit 0
fi

# Run under PTY. Capture termios state before and after the qorejs invocation
# from the *same* PTY session so we directly observe whether ~RawMode() ran.
out=$(script -qc "orig=\$(stty -g); $BIN fixtures/tui-smoke.qml; rc=\$?; now=\$(stty -g); echo EXIT:\$rc; [ \"\$orig\" = \"\$now\" ] && echo TERMIOS:RESTORED || echo TERMIOS:CHANGED" /dev/null)
# Strip CRs and ANSI CSI sequences so markers we look for aren't prefixed
# by the alt-screen enter/leave bytes the script under test emits.
clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')

echo "$clean" | grep -q 'SCREEN_OK'      || { echo "FAIL: SCREEN_OK marker missing"; echo "--- raw ---"; echo "$out"; exit 1; }
echo "$clean" | grep -q 'EXIT:0'         || { echo "FAIL: non-zero exit";            echo "--- raw ---"; echo "$out"; exit 1; }
echo "$clean" | grep -q 'TERMIOS:RESTORED' || { echo "FAIL: termios not restored";    echo "--- raw ---"; echo "$out"; exit 1; }

echo "OK"
