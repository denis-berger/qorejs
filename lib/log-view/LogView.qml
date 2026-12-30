import QtQml
import Tui
import Log

// Shows the `Log` history in a terminal: docs/qorejs/14-logging.md, "LogView". On Log.logged it reads
// the records that are new; only the lines that are seen are items.
ScrollView {
    id: root

    // Only records of this category, empty for all.
    property string categoryFilter: ""
    // "dbg", "inf", "wrn" or "err". For the view only, what is logged does not change.
    property string minLevel: "dbg"
    // Only records of this session, empty for all of the process. By default that of this engine: a
    // client of `qorejs --serve` must not see the records of the others, and Log.history() has them
    // all. Where origins are not tracked Log.origin is empty.
    property string originFilter: Log.origin
    // Goes on to the newest line while the end is seen: who scrolls up can read there.
    property bool follow: true
    // [HH:mm:ss] in front of each record.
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
            // A record of the host has no origin and never matches one, as in
            // LogBackend::setOriginFilter().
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
