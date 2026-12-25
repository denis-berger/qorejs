#!/usr/bin/env bash
# Verifies the C++ embedding demo (examples/embed/shared-tracker.cpp): two
# QQmlEngines on one thread sharing a single EventTracker. Asserts both engines'
# async ops are accounted on the one tracker (count 2 → 0) and the host loop
# survives top-level completion (exits 0, not auto-quit). Skips cleanly if the
# example wasn't built (QOREJS_BUILD_EXAMPLES=OFF).
set -u
BIN="${QOREJS_BIN:-../build/qorejs}"
case "$BIN" in /*) ;; *) BIN="$(cd "$(dirname "$BIN")" && pwd)/$(basename "$BIN")";; esac
DEMO="$(dirname "$BIN")/qore-embed-demo"

if [[ ! -x "$DEMO" ]]; then
    echo "SKIP: qore-embed-demo not built (QOREJS_BUILD_EXAMPLES=OFF?)"
    exit 0
fi

fails=0
# Run from the build dir so the Qore/Tui QML plugins resolve off <exe-dir>/qml.
out=$(cd "$(dirname "$DEMO")" && "$DEMO" 2>&1)
rc=$?

[[ "$rc" == "0" ]] || { echo "FAIL: demo exit code: got '$rc', want 0"; fails=$((fails+1)); }

check_has() { grep -qF "$1" <<<"$out" || { echo "FAIL: missing line: $1"; fails=$((fails+1)); }; }
check_has "pending async ops on shared tracker: 2"
check_has "ping from engine A"
check_has "ping from engine B"
check_has "ping from A timer"
check_has "ping from B timer"
check_has "remaining after timers: 0"

check=$(cd "$(dirname "$DEMO")" && timeout 20 ./qore-embed-check 2>&1) \
    || { echo "FAIL: qore-embed-check: $check"; fails=$((fails+1)); }

if [[ "$fails" -ne 0 ]]; then
    echo "----- demo output -----"; echo "$out"; echo "-----------------------"
    exit 1
fi
echo "ok: shared-tracker embedding demo"
exit 0
