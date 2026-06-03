#!/usr/bin/env bash
# Run a .qml under this project's minimal headless host `qoreml` (Qt core + QML,
# no QtGui/QtQuick). Only the Tui import path is needed — no QPA platform, even
# headless. Override the module path with $QML_IMPORT_PATH.
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
exec "$root/build/qoreml" -I "${QML_IMPORT_PATH:-$root/build/qml}" "$@"
