#!/usr/bin/env bash
# The delegates of a Repeater are between the items around it, and follow what they are bound to.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *

def shows(*rows):
    app.check([row.strip() for row in app.screen() if row] == ["Header", *rows, "Footer"],
              "not %s" % (rows,))

app = Program("fixtures/tui-repeater.qml", ready="Header")
shows("> item 0", "item 1", "item 2")
app.send(DOWN)
app.wait("> item 1")
shows("item 0", "> item 1", "item 2")
app.send(ENTER)
app.finish()
PY
