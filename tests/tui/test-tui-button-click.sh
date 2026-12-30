#!/usr/bin/env bash
# Enter clicks a Button.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-button-click.qml")
app.send(ENTER)
app.finish("CLICKED")
PY
