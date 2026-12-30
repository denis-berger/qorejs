#!/usr/bin/env bash
# Screen.mouseMode and mouseEnabled:
#   - Implicit: a Button without mouseEnabled gets the click
#   - Implicit, in a container with mouseEnabled "off": the click goes to the Screen
#   - None, the default: the terminal is not asked to report the mouse
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *

for name, text in ("implicit", "IMPLICIT_CLICKED"), ("off", "OFF_OK"):
    app = Program("fixtures/tui-mouse-mode-%s.qml" % name, ready="Click")
    app.send(click(5, 3))
    app.finish(text)

app = Program("fixtures/tui-mouse-mode-none.qml")
app.send(CTRL_C)
app.finish()
app.check(b"\x1b[?1002h" not in app.raw, "the mouse is switched on")
PY
