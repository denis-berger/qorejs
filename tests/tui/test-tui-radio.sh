#!/usr/bin/env bash
# RadioSet: the arrow keys move the focus, Space selects, one is checked at a time.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-radio.qml")
app.send(DOWN, b" ", DOWN, b" ", b"d")
app.finish("RADIO_OK")
PY
