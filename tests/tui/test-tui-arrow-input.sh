#!/usr/bin/env bash
# An Input keeps the focus on an arrow key; Tab leaves it.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-arrow-input.qml")
app.send(RIGHT, TAB, ENTER)
app.finish("ARROW_INPUT_OK")
PY
