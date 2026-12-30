#!/usr/bin/env bash
# Tab moves the focus from an Input to a Button.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-focus-mixed.qml")
app.send(TAB, ENTER)
app.finish("FOCUS_MIXED_OK")
PY
