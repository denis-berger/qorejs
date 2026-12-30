#!/usr/bin/env bash
# A key that the focused item does not handle goes to its parent, which exits on Enter.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-bubble.qml")
app.send(b"a", ENTER)
app.finish()
PY
