#!/usr/bin/env bash
# Hiding the focused item moves the focus to the next one.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-focus-visible.qml")
app.send(b"h", ENTER)
app.finish("SECOND_FOCUSED")
PY
