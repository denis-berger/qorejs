#!/usr/bin/env bash
# Tab moves the focus, and the keys go on to the Screen, which exits on Enter.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-focus.qml")
app.send(b"x", TAB, b"y", ENTER)
app.finish()
PY
