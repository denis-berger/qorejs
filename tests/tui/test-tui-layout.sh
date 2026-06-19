#!/usr/bin/env bash
# v0.7 milestone 4: Yoga layout (Hbox, Vbox, fillWidth, nested)
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v script >/dev/null 2>&1; then
    echo "SKIP: 'script' not available"
    exit 0
fi

run_fixture() {
    local name="$1" marker="$2"
    local out
    out=$(script -qc "$BIN fixtures/$name" /dev/null 2>&1)
    local clean
    clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')
    printf '%s' "$clean" | grep -q "$marker" || { echo "FAIL: $name — $marker missing"; echo "--- output ---"; echo "$clean"; return 1; }
    printf '%s' "$clean" | grep -q 'FAIL'     && { echo "FAIL: $name — assertion failed (see above)"; echo "--- output ---"; echo "$clean"; return 1; }
    echo "OK: $name"
}

fail=0
run_fixture tui-layout.qml     LAYOUT_OK  || fail=$((fail+1))
run_fixture tui-vbox-layout.qml VBOX_OK    || fail=$((fail+1))
run_fixture tui-fill-width.qml  FILL_OK    || fail=$((fail+1))
run_fixture tui-nested-layout.qml NESTED_OK || fail=$((fail+1))

[ "$fail" -eq 0 ] && exit 0 || exit 1
