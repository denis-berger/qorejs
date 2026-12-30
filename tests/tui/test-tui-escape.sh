#!/usr/bin/env bash
# An ESC byte with nothing after it is Key.Escape, once the 50 ms for the rest of a sequence are over.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-escape.qml")
app.send(ESCAPE)
app.finish("GOT_ESCAPE")
PY
