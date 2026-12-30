#!/usr/bin/env bash
# The wheel gets to Screen.onWheel, which exits.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-mouse-scroll.qml", ready="scrolls: 0")
app.send(b"\x1b[<65;5;3M")
app.finish()
PY
