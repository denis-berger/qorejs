#!/usr/bin/env bash
# lastModifiers for Ctrl-A and Alt-X (ESC and the letter in one piece).
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-modifiers.qml")
app.send(b"\x01", b"\x1bx")
app.finish("CTRL_OK", "ALT_OK")
PY
