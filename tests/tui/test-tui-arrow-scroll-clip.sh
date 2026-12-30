#!/usr/bin/env bash
# The arrow keys never move the focus to an item that is scrolled out of its ScrollView.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-arrow-scroll-clip.qml")
app.send(UP, ENTER)
app.finish("ARROW_SCROLL_CLIP_OK")
PY
