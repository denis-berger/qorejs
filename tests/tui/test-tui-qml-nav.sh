#!/usr/bin/env bash
# Tab and the arrow keys move the focus over Buttons.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-qml-nav.qml")
app.send(TAB, RIGHT, ENTER)
app.finish("A:0;B:1", "B:0;C:1")
PY
