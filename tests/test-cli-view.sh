#!/usr/bin/env bash
# examples/cli-view.js, the full-screen front-end of the CLI (lib/cli-view.qml): the tree and a
# table, and the forms for `add` (a) and `set` (e).
. "$(dirname "$0")/helpers/pty.sh" <<'PY'
from terminal import *

def run(*keys):
    app = Program("../examples/cli-view.js", size=(90, 24), ready="eth0")
    app.send(*keys, CTRL_D, pause=0.3)
    app.finish("system", "interface", "eth0", "wlan0")
    for bad in "TypeError", "undefined", "Binding loop":
        app.check(bad not in app.text, bad)
    return app

# Enter in the field, then Tab, which leaves it: the "QQ" goes elsewhere.
app = run(b"a", b"newX", ENTER, TAB, b"QQ", TAB, TAB, TAB, ENTER)
app.check("newX" in app.text and "newXQQ" not in app.text, "add")

app = run(b"e", b"ZZZ", TAB, TAB, TAB, TAB, ENTER)
app.check("ZZZeth0" in app.text, "set")

# Without Enter in the field: OK alone takes what is typed.
app = run(b"a", b"newZ", TAB, TAB, TAB, TAB, ENTER)
app.check("newZ" in app.text and "required" not in app.text, "add without Enter")
PY
