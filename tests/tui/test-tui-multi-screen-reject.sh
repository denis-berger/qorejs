#!/usr/bin/env bash
# One Screen at a time on the controlling terminal: a second one is refused.
# test-tui-multi-screen.sh has those that are not on it.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *
Program("fixtures/multi-screen-reject.qml", ready=None).finish("REJECT_OK")
PY
