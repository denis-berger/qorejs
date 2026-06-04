#!/usr/bin/env bash
# v0.8: Border drawing with and without title.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v script >/dev/null 2>&1; then
    echo "SKIP: 'script' not available"
    exit 0
fi

run_fixture() {
    local fixture="$1" marker="$2"
    local out clean
    out=$(script -qc "$BIN fixtures/$fixture" /dev/null 2>&1)
    clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')
    if printf '%s' "$clean" | grep -q "$marker"; then
        return 0
    else
        echo "FAIL: $marker missing in $fixture"
        echo "--- output ---"
        echo "$clean"
        return 1
    fi
}

run_fixture tui_border.qml BORDER_OK         || exit 1
run_fixture tui_border_notitle.qml BORDER_NOTITLE_OK || exit 1

echo "OK"
