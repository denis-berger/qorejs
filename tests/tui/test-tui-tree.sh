#!/usr/bin/env bash
# Tree: Right expands, Down moves on, Enter activates a leaf.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
app = Program("fixtures/tui-tree.qml")
app.send(RIGHT, DOWN, ENTER, b"d")
app.finish("TREE_OK")
PY
