#!/usr/bin/env bash
# A click on an item that takes the focus moves it there.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-mouse-focus.qml")
app.send(click(2, 3))
app.finish("FOCUS_OK")
PY
