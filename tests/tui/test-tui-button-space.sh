#!/usr/bin/env bash
# Space clicks a Button.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-button-space.qml")
app.send(b" ")
app.finish("SPACE_CLICKED")
PY
