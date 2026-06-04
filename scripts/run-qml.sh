#!/usr/bin/env bash
# Run a Tui .qml under the stock Qt `qml` tool (qml6) — proving the Tui module
# works in any QML host, not just qorejs.
#
#   scripts/run-qml.sh examples/tui/tui-button.qml [qml args...]
#
# The Tui module is imported from the build tree (build/qml). After
# `cmake --install`, the module is on the default QML import path and the -I is
# no longer needed.
#
# Note: qorejs-only globals (exit/argv/require/...) don't exist under the stock
# `qml` tool — use Qt.quit() to exit. Declarative Process{}/TcpSocket{} live in
# qorejs's `Qore` module, so those examples only run under qorejs.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
qml_path="${QML_IMPORT_PATH:-$root/build/qml}"

qml_bin="$(command -v qml6 || command -v qml || true)"
if [[ -z "$qml_bin" ]]; then
    echo "qml tool not found. On Debian: sudo apt install qml-qt6" >&2
    exit 1
fi

# The qml tool links QtGui and needs a QPA platform; default to offscreen when
# there's no display so it starts headless. The TUI renders to the terminal
# regardless of the platform plugin.
if [[ -z "${QT_QPA_PLATFORM:-}" && -z "${DISPLAY:-}" && -z "${WAYLAND_DISPLAY:-}" ]]; then
    export QT_QPA_PLATFORM=offscreen
fi

exec "$qml_bin" -I "$qml_path" "$@"
