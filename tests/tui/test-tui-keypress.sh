#!/usr/bin/env bash
# The Screen gets keyPressed; "q" exits.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-keypress.qml")
app.send(b"a", b"q")
app.finish()
PY
