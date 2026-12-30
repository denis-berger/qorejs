#!/usr/bin/env bash
# Tab moves the focus and is not a key for the items. What they get goes on to the Screen, which
# exits on Enter.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-focus.qml")
app.send(b"x", TAB, b"y", ENTER)
app.finish("LOG:A:120;B:121;B:16777220;")
PY
