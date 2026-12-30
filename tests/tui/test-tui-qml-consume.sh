#!/usr/bin/env bash
# A focused Button takes Enter, it does not go on to the container.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-qml-consume.qml")
app.send(ENTER, b"q")
app.finish("CLICK;")
app.check("VBOX;" not in app.text, "Enter went on to the container")
PY
