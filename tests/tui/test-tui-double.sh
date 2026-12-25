#!/usr/bin/env bash
# v0.7 milestone 1: a second Tui.Screen must throw a QML error
# (single-instance enforcement, plans/done/001-tui.md §7.13).
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v script >/dev/null 2>&1; then
    echo "SKIP: 'script' not available"
    exit 0
fi

out=$(script -qc "$BIN fixtures/tui-double.qml" /dev/null)
clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')

echo "$clean" | grep -q 'DOUBLE_OK' || { echo "FAIL: second Screen was accepted"; echo "--- raw ---"; echo "$out"; exit 1; }

echo "OK"
