#!/usr/bin/env bash
# A click in a TextEdit moves its cursor.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-mouse-textedit.qml", ready="ghijkl")
app.send(click(4, 3))
app.finish("TEXTEDIT_CURSOR_2_3")
PY
