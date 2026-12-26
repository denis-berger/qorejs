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
// so it needs no cross-plugin C++ linkage: Tui renders it, `Log` feeds it. On
// `Log.onLogged` (at most once per loop turn) it reads the records that are new;
// only the lines that are seen are items. Scroll with the ScrollView's own
// keys/wheel (Up/Down/PgUp/PgDn/Home/End) once focused.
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
    // Auto-scroll to the newest line as records arrive, while the end is seen: who
    // scrolls up can read there, and End goes on following.
    property bool follow: true
    // Prefix each line with a [HH:mm:ss] wall-clock time from the record.
    property bool showTime: false

    // The records shown (as Log.history() has them), the newest 4096 of them.
    property var rows: []
    readonly property int count: rows.length

    showScrollBar: true
    contentHeight: Math.max(1, _lines.length)      // 0 would be: as high as the content is

    // A message with line breaks takes several rows: { text, fg, first } for each,
    // `first` at the one a record begins with.
    property var _lines: []
    property int _next: 0            // number of the first record not read yet
    property bool _tail: true        // the end is seen, or was when it moved away
    readonly property int _maxRows: 4096

    readonly property var _ranks: ({ dbg: 0, debug: 0, inf: 1, info: 1, wrn: 2, warn: 2,
                                     warning: 2, err: 3, error: 3, critical: 3 })
    // Colors that can be read on a dark and on a light background.
    readonly property var _colors: [0x808080, -1, 0xB58900, 0xD04040]

    function _time(ms) {
        var d = new Date(ms);
        function p(n) { return (n < 10 ? "0" : "") + n; }
        return p(d.getHours()) + ":" + p(d.getMinutes()) + ":" + p(d.getSeconds());
    }

    function _shown(r) {
        return (!categoryFilter.length || r.category === categoryFilter)
            // An empty record origin (the host's own records) never matches a
            // non-empty filter — same rule as LogBackend::setOriginFilter.
            && (!originFilter.length || r.origin === originFilter)
            && _ranks[r.level] >= _ranks[minLevel];
    }

    function _addLines(r) {
        var text = (showTime ? "[" + _time(r.time) + "] " : "")
                 + "[" + r.level.toUpperCase() + "] "
                 + (r.category.length ? "[" + r.category + "] " : "")
                 + r.msg;
        var fg = _colors[_ranks[r.level]];
        text.split("\n").forEach((line, i) => _lines.push({ text: line, fg: fg, first: i === 0 }));
    }

    // Reads what is new.
    function _read() {
        var fresh = Log.history(_next);
        if (!fresh.length)
            return;
        _next = fresh[fresh.length - 1].seq + 1;
        fresh = fresh.filter(_shown);
        if (!fresh.length)
            return;
        fresh.forEach(r => { rows.push(r); _addLines(r); });

        // The oldest go. Who reads further down goes on seeing the same lines.
        var gone = 0;
        if (rows.length > _maxRows) {
            var records = rows.length - _maxRows;
            rows.splice(0, records);
            while (records > 0 || !_lines[gone].first)
                if (_lines[gone++].first)
                    --records;
            _lines.splice(0, gone);
        }
        var y = scrollY - gone;
        rowsChanged();
        _linesChanged();
        if (follow && _tail)
            scrollY = _lines.length;
        else if (gone)
            scrollY = y;
    }

    // Begins again with all records that are there.
    function refresh() {
        if (_ranks[minLevel] === undefined)
            console.warn("LogView: unknown minLevel '" + minLevel + "' (dbg, inf, wrn or err)");
        rows = [];
        _lines = [];
        _next = 0;
        _tail = true;
        _read();
    }

    onOriginFilterChanged: refresh()
    onCategoryFilterChanged: refresh()
    onMinLevelChanged: refresh()
    onShowTimeChanged: refresh()
    onScrollYChanged: _tail = atYEnd
    onHeightChanged: if (follow && _tail) scrollY = _lines.length
    onFollowChanged: if (follow) scrollY = _lines.length

    Component.onCompleted: refresh()
    Connections {
        target: Log
        function onLogged() { root._read(); }
    }

    // As many labels as there can be rows, moved to where the view is.
    Vbox {
        Tui.topMargin: root.scrollY
        Repeater {
            model: root.height
            delegate: Label {
                Tui.fillWidth: true
                readonly property var line: root._lines[root.scrollY + index]
                visible: line !== undefined
                fg: line ? line.fg : -1
                text: line ? line.text : ""
            }
        }
    }
}
