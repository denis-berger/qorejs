#!/usr/bin/env bash
# The key parser: a letter, an arrow key and one with Ctrl, then Enter, which exits.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-keys.qml")
app.send(b"a", UP, b"\x1b[1;5A", ENTER)
app.finish("KEY:97:a:0\nKEY:16777235::0\nKEY:16777235::2\nKEY:16777220::0\n")   # the third with Ctrl
PY
