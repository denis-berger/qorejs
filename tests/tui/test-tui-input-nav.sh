#!/usr/bin/env bash
# Home and End in an Input: "abc" becomes "XabcY".
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-input-nav.qml")
app.send(b"abc", b"\x1b[H", b"X", b"\x1b[F", b"Y", ENTER)
app.finish("INPUT_NAV_OK")
PY
