#!/usr/bin/env bash
# A click in an Input moves its cursor.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-mouse-input.qml", ready="hello world")
app.send(click(5, 1))
app.finish("INPUT_CURSOR_4")
PY
