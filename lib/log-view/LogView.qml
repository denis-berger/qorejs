import QtQml
import Tui
import Log

// LogView — a level-colored, filterable terminal log viewer bound to the `Log`
// ring buffer. Drop into any Tui Screen:
//
//   import Tui
//   import LogView
//   Screen { LogView { Tui.fillHeight: true; Tui.fillWidth: true; focus: true } }
//
// It is a composition (pure QML) over `Tui.ScrollView` — NOT a C++ Tui widget —
// so it needs no cross-plugin C++ linkage: Tui renders it, `Log` feeds it. It
// refreshes on `Log.onLogged` (the coalesced main-thread change signal from the
// deferred flush — plan §2.2), pulling `Log.history()` and re-filtering; when
// `follow` is set it auto-tails to the newest line. Scroll with the ScrollView's
// own keys/wheel (Up/Down/PgUp/PgDn) once focused.
ScrollView {
    id: root

    // Show only records in this category (empty = all categories).
    property string categoryFilter: ""
    // Minimum level shown: "dbg" | "inf" | "wrn" | "err". Independent of the
    // source category gate — this filters the VIEW, not emission.
    property string minLevel: "dbg"
    // Show only records emitted by this session (plans/009-tui-remote.md §6.4).
    // Defaults to THIS engine's own origin, which makes a LogView inside a
    // document served by `qorejs --serve` show its own client's records and not
    // the other tenants' — Log.history() is the PROCESS-wide ring, so an
    // unfiltered view on a multi-client host leaks between clients. Inert
    // everywhere else: `Log.origin` is empty in a single-engine host and
    // whenever origin tracking is off, and an empty filter shows everything.
    // Set to "" to deliberately watch the whole process.
    property string originFilter: Log.origin
    // Auto-scroll to the newest line as records arrive.
    property bool follow: true
    // Prefix each line with a [HH:mm:ss] wall-clock time from the record.
    property bool showTime: false

    // The filtered rows currently shown (array of Log.history() records).
    property var rows: []
    readonly property int count: rows.length

    showScrollBar: true

    // Severity rank mirroring LogBackend::logSeverityRank (dbg<inf<wrn<err).
    function _rank(l) { return l === "err" ? 3 : l === "wrn" ? 2 : l === "inf" ? 1 : 0; }
    // ANSI 16-color per level: dbg=bright-black(8), inf=default(-1),
    // wrn=yellow(3), err=red(1). A future revision can route these through
    // Theme roles; fixed indices keep the first cut host-agnostic.
    function _color(l) { return l === "err" ? 1 : l === "wrn" ? 3 : l === "dbg" ? 8 : -1; }
    function _time(ms) {
        var d = new Date(ms);
        function p(n) { return (n < 10 ? "0" : "") + n; }
        return p(d.getHours()) + ":" + p(d.getMinutes()) + ":" + p(d.getSeconds());
    }

    // Rebuild the visible rows from the ring, applying the category + level
    // filters, then re-tail if following. O(ring) per call — acceptable at the
    // 4096-record cap and low log volume; coalesced to one call per loop turn by
    // Log.logged.
    function refresh() {
        var h = Log.history();
        var min = _rank(minLevel);
        var out = [];
        for (var i = 0; i < h.length; ++i) {
            var r = h[i];
            if (categoryFilter.length && r.category !== categoryFilter)
                continue;
            // An empty record origin (the host's own records) never matches a
            // non-empty filter — same rule as LogBackend::setOriginFilter.
            if (originFilter.length && r.origin !== originFilter)
                continue;
            if (_rank(r.level) < min)
                continue;
            out.push(r);
        }
        rows = out;
        contentHeight = out.length;   // one row per record (no wrap)
        if (follow)
            Qt.callLater(function() { root.scrollY = root.contentHeight; });
    }

    onOriginFilterChanged: refresh()
    onCategoryFilterChanged: refresh()
    onMinLevelChanged: refresh()

    Component.onCompleted: refresh()
    Connections {
        target: Log
        function onLogged() { root.refresh(); }
    }

    // Tui's Repeater takes an INTEGER model (a count + `index` context prop —
    // no `modelData`), so drive it by rows.length and index into rows[index].
    Vbox {
        Repeater {
            model: root.rows.length
            delegate: Label {
                Tui.fillWidth: true
                property var rec: root.rows[index]
                fg: rec ? root._color(rec.level) : -1
                text: rec
                    ? ((root.showTime ? "[" + root._time(rec.time) + "] " : "")
                       + "[" + rec.level.toUpperCase() + "] "
                       + (rec.category.length ? "[" + rec.category + "] " : "")
                       + rec.msg)
                    : ""
            }
        }
    }
}
