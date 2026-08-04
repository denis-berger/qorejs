#!/usr/bin/env bash
# End-to-end cover for examples/rtt-tui.{js,qml} — the RTT terminal — driven
# headless (QOREJS_TTY=buffer) against two local fake `rtt server` pipes. No
# terminal, no openocd, no hardware. The shell pane is always a real terminal
# emulator; the three modes differ only in where the LOG stream goes:
#   split (default): the real terminal scrollback above the region (ANSI intact,
#     the host terminal renders it) — unlimited history, prompt never shoved.
#   mix: interleaved into the emulator (Zephyr console style) — chronological
#     against your commands, but capped at the pane's scrollback ring.
#   both: each of the above.
#
# What it pins, beyond "it renders":
#   - a Zephyr-shaped ANSI-coloured log line
#   - the shell pane RENDERS the device's ANSI (colours consumed into cells,
#     not stripped as text) — the inversion of the old strip-then-LogView design
#   - the per-mode log routing above, asserted in BOTH directions (split must not
#     leak the record into the pane; mix/both must show it there)
#   - a typed line reaches the device as "<line>\r" (raw Enter), not echoed local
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
