#!/usr/bin/env bash
# examples/rtt-tui.qml without a terminal (rtt-tui-check.js). The shell is on the screen with its
# colours, and what is typed goes to the device; the log is, by mode,
#   split (default)   above the region, where the terminal keeps it
#   mix               in the pane, among the output
#   both              in both
# "split" must not have it in the pane.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

PLUGIN_DIR="$(cd "$(dirname "$BIN")" && pwd)/qml/Qore"
for p in JLink Network; do
    if [[ ! -f "$PLUGIN_DIR/$p/qmldir" ]]; then
        echo "SKIP: binding '$p' not built"
        exit 0
    fi
done

for mode in split mix both; do
    out=$("$BIN" rtt-tui-check.js "$mode" 2>&1) || {
        echo "FAIL: rtt-tui-check.js ($mode) exited nonzero"
        echo "$out"
        exit 1
    }
    if ! grep -q "RTT-TUI-OK $mode" <<<"$out"; then
        echo "FAIL: the check did not report success for $mode"
        echo "$out"
        exit 1
    fi
done

echo "test-rtt-tui: all pass (split + mix + both)"
