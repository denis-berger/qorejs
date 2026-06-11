// Pure-QML reimplementation of Tui.Spinner, built on the base Item.
// A 1-cell animated indicator cycling a frame set on a QtQml Timer. Compare
// src/tui/widgets/spinner.cpp — same frame sets and 80ms default cadence.
import Tui
import QtQml

Item {
    id: root

    property bool running: true
    property int style: Spinner.Dots   // Spinner.Dots | .Line | .Box | .Star
    property int interval: 80
    property int fg: -1
    property int bg: -1

    // Indexed by Spinner.SpinnerStyle (Dots=0, Line=1, Box=2, Star=3).
    readonly property var _sets: [
        ["⠋", "⠙", "⠹", "⠸", "⠼", "⠴", "⠦", "⠧", "⠇", "⠏"],
        ["|", "/", "-", "\\"],
        ["◰", "◳", "◲", "◱"],
        ["✶", "✸", "✹", "✺", "✹", "✷"]
    ]
    property int _frame: 0

    contentWidth: 1
    contentHeight: 1

    onStyleChanged: { if (_sets[style] === undefined) return; _frame = 0; requestRender(); }

    Timer {
        interval: Math.max(1, root.interval)
        running: root.running
        repeat: true
        onTriggered: {
            var frames = root._sets[root.style];
            if (frames) { root._frame = (root._frame + 1) % frames.length; root.requestRender(); }
        }
    }

    onPaintRequested: function(p) {
        var frames = root._sets[root.style];
        if (!frames) return;
        var base = resolveThemed("base", root.fg, root.bg, 0);
        var acc = resolveSecondary("accent", base);
        p.text(0, 0, frames[root._frame % frames.length], acc.fg, acc.bg, acc.attrs);
    }
}
