#!/usr/bin/env bash
# Runs a Tui .qml with Qt's own `qml` tool:
#
#   scripts/run-qml.sh examples/tui/tui-button.qml [qml args...]
#
# There are no globals of qorejs (use Qt.exit()), and no `Process` or other types it registers.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
qml_path="${QML_IMPORT_PATH:-$root/build/qml}"

qml_bin="$(command -v qml6 || command -v qml || true)"
if [[ -z "$qml_bin" ]]; then
    echo "qml tool not found. On Debian: sudo apt install qml-qt6" >&2
    exit 1
fi

# The tool links QtGui, which wants a platform even though Tui draws to the terminal.
if [[ -z "${QT_QPA_PLATFORM:-}" && -z "${DISPLAY:-}" && -z "${WAYLAND_DISPLAY:-}" ]]; then
    export QT_QPA_PLATFORM=offscreen
fi

exec "$qml_bin" -I "$qml_path" "$@"
