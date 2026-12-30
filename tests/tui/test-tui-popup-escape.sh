#!/usr/bin/env bash
# Escape closes a modal Popup with closeOnEscape.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-popup-escape.qml")
app.send(ESCAPE)
app.finish("POPUP_CLOSED")
PY
