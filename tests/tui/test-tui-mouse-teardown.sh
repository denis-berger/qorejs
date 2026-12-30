#!/usr/bin/env bash
# The terminal does not report the mouse any more after the exit. The Screen is never destroyed,
# so its destructor cannot see to that.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-mouse-teardown.qml")
app.check(b"\x1b[?1002h" in app.raw, "the mouse was never switched on")
app.send(CTRL_C)
app.finish()
app.check(b"\x1b[?1002l" in app.raw and b"\x1b[?1006l" in app.raw, "the mouse is still on")
PY
