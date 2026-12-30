#!/usr/bin/env bash
# A click on a Button emits clicked().
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-mouse-click.qml", ready="Click")
app.send(click(5, 3))
app.finish("MOUSE_CLICKED")
PY
