#!/usr/bin/env bash
# The Screen gets keyPressed for every letter, with its code and text; "q" exits.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-keypress.qml")
app.send(b"a", b"q")
app.finish("KEY:97:a:0\nKEY:113:q:0\n")
PY
