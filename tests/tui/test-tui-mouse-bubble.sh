#!/usr/bin/env bash
# A press that is not accepted goes up through the items with mouseEnabled.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-mouse-bubble.qml")
app.send(click(4, 3))
app.finish("BUBBLE_OK")
PY
