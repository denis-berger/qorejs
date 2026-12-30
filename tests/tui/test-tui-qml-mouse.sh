#!/usr/bin/env bash
# mouseMode Implicit: a click on a Button emits clicked().
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-qml-mouse.qml")
app.send(click(3, 1))
app.finish("QMLBTN_CLICKED")
PY
