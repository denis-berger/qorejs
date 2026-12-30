#!/usr/bin/env bash
# The arrow keys move the focus in two directions, over a grid.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-arrow-nav.qml")
app.send(RIGHT, RIGHT, RIGHT, DOWN, LEFT, LEFT, UP, ENTER)
app.finish("ARROW_NAV_OK")
PY
