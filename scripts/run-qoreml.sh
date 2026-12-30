#!/usr/bin/env bash
# Runs a .qml with qoreml of the build tree.
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
exec "$root/build/qoreml" -I "${QML_IMPORT_PATH:-$root/build/qml}" "$@"
