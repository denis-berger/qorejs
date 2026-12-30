#!/usr/bin/env bash
# LogView (lib/log-view) on a terminal: levels, filters, following the newest record.
. "$(dirname "$0")/../helpers/pty.sh" <<'PY'
from terminal import *

def rows(fixture):
    """What is inside the border, without the scroll bar."""
    app = Program(fixture)
    app.finish()
    return app, [row.strip("│█ ") for row in app.screen() if row.startswith("│")]

app, log = rows("fixtures/tui-logview.qml")
app.check(log[:4] == ["[INF] [net] hello world", "[WRN] [net] careful now", "[ERR] [db] boom", ""], log)

# categoryFilter "net", minLevel "wrn"
app, log = rows("fixtures/tui-logview-filter.qml")
app.check("kept net warning" in log[0] and not any(log[1:]), log)

# 30 records with showTime in four rows
app, log = rows("fixtures/tui-logview-follow.qml")
app.check(len(log) == 4 and all(re.fullmatch(r"\[\d\d:\d\d:\d\d\] \[INF\] \[net\] event #%d" % n, row)
                                for n, row in enumerate(log, 26)), log)
PY
