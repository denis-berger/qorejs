#!/usr/bin/env bash
# examples/cli-tui.js, the line front-end of the CLI (lib/cli-tui.qml): completion, navigation,
# `print`, `add`, `?` and Ctrl-D.
. "$(dirname "$0")/helpers/pty.sh" <<'PY'
from terminal import *
app = Program("../examples/cli-tui.js", ready="cli]")
app.send(b"sys", TAB, ENTER, b"/interface\r", b"print\r",
         b"add name=eth1 type=ethernet running=true\r", b"print\r", b"?\r", CTRL_D, pause=0.3)
app.finish("/system>", "eth0", "ethernet", "wlan0", "eth1", "print", "add", "remove")
PY
