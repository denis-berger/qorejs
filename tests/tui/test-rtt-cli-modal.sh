#!/usr/bin/env bash
# The `tui` verb typed at examples/rtt-cli.js's own modal shell — the path that
# was refused until the CLI front-end learned to host a fullscreen modal
# (lib/cli.js core.openModal + lib/cli-tui.qml, plans/done/019-tui-from-repl.md's
# mechanism without the C++). Driven headless (QOREJS_TTY=buffer) against local
# fake `rtt server` pipes: no terminal, no openocd, no hardware.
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

out=$("$BIN" rtt-modal-check.js 2>&1) || {
    echo "FAIL: rtt-modal-check.js exited nonzero"
    echo "$out"
    exit 1
}
if ! grep -q "RTT-MODAL-OK" <<<"$out"; then
    echo "FAIL: the check did not report success"
    echo "$out"
    exit 1
fi
# A stale signal handler from the closed modal throws on the process output —
# the check cannot see the console from under the buffer tty, so grep here.
if grep -q "TypeError" <<<"$out"; then
    echo "FAIL: a disconnected modal handler still fired"
    echo "$out"
    exit 1
fi

echo "test-rtt-cli-modal: all pass"
