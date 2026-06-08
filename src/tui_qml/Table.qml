// Pure-QML reimplementation of Tui.Table, built on the base Item.
// Multi-column data display with an optional header row, scrolling, and
// keyboard/mouse navigation. Compare src/tui/widgets/table.cpp — same
// columns/model/currentIndex semantics, per-column clip, header offset.
import Tui 1.0

Item {
    id: root

    property var columns: []          // [{ header, width, key }]
    property var model: []            // [{ key: value, ... }]
    property int currentIndex: 0
    readonly property var currentItem:
        (currentIndex >= 0 && currentIndex < model.length) ? model[currentIndex] : ({})
    readonly property int count: model.length
    property bool showHeader: true
    property string separator: " "
    property int fg: -1
    property int bg: -1
    property int selectedFg: -1
    property int selectedBg: -1
    property int headerFg: -1
    property int headerBg: -1
    signal accepted()

    property int _scroll: 0
    readonly property int _sepW: Render.textWidth(separator)

    readonly property int _totalWidth: {
        if (columns.length === 0) return 0;
        var w = 0;
        for (var c = 0; c < columns.length; ++c) w += (columns[c].width || 10);
        return w + (columns.length - 1) * _sepW;
    }
    contentWidth: _totalWidth
    contentHeight: model.length + (showHeader ? 1 : 0)

    onCurrentIndexChanged: { _clamp(); _ensureVisible(); requestRender(); }
    onModelChanged: { _clamp(); _ensureVisible(); requestLayout(); }

    function _clamp() {
        var v = model.length === 0 ? 0 : Math.max(0, Math.min(currentIndex, model.length - 1));
        if (v !== currentIndex) currentIndex = v;
    }
    function _ensureVisible() {
        var rows = height - (showHeader ? 1 : 0);
        if (rows <= 0) return;
        if (currentIndex < _scroll) _scroll = currentIndex;
        else if (currentIndex >= _scroll + rows) _scroll = currentIndex - rows + 1;
    }
    // Truncate to at most `max` terminal columns (drops a wide char straddling
    // the edge), mirroring table.cpp clipToCells for parity.
    function _clip(s, max) {
        if (max <= 0 || s === undefined || s === null) return "";
        s = "" + s;
        var w = 0, out = "";
        for (var i = 0; i < s.length; ++i) {
            var cw = Render.textWidth(s.charAt(i));
            if (cw === 0) continue;
            if (w + cw > max) break;
            w += cw; out += s.charAt(i);
        }
        return out;
    }

    onPaintRequested: function(p) {
        if (columns.length === 0) return;

        // Four-role resolution (mirrors table.cpp exactly).
        var base = resolveThemed("base", root.fg, root.bg, 0);

        // Header: 3-tier fallback (explicit prop > Header role > base).
        var hd = resolveRole("header");
        var hFg = root.headerFg >= 0 ? root.headerFg : (hd.fg >= 0 ? hd.fg : base.fg);
        var hBg = root.headerBg >= 0 ? root.headerBg : (hd.bg >= 0 ? hd.bg : base.bg);
        var hAttrs = hd.attrs ? hd.attrs : 8; // AttrBold fallback

        // Selection + Focus (same pattern as List).
        var sel = resolveThemed("selection", root.selectedFg, root.selectedBg, 0);
        var f   = resolveRole("focus");
        var focusAttrs = (f.fg >= 0 || f.bg >= 0 || f.attrs) ? f.attrs : 16;

        var dataStart = 0;
        if (showHeader) {
            var col = 0;
            for (var c = 0; c < columns.length; ++c) {
                if (c > 0) { p.text(col, 0, separator, hFg, hBg, hAttrs); col += _sepW; }
                p.text(col, 0, _clip(columns[c].header, columns[c].width || 10), hFg, hBg, hAttrs);
                col += (columns[c].width || 10);
            }
            dataStart = 1;
        }
        var visibleRows = p.height() - dataStart;
        for (var r = 0; r < visibleRows; ++r) {
            var idx = _scroll + r;
            if (idx >= model.length) break;
            var isSel = (idx === currentIndex);
            var s = isSel ? sel : base;
            var attrs = s.attrs;
            if (isSel && root.activeFocus) attrs |= focusAttrs;
            var row = model[idx] || {};
            var cc = 0, rowRow = dataStart + r;
            for (var k = 0; k < columns.length; ++k) {
                if (k > 0) { p.text(cc, rowRow, separator, s.fg, s.bg, attrs); cc += _sepW; }
                p.text(cc, rowRow, _clip(row[columns[k].key], columns[k].width || 10), s.fg, s.bg, attrs);
                cc += (columns[k].width || 10);
            }
        }
    }

    onKeyPressed: function(key, text) {
        var pg = Math.max(1, height - (showHeader ? 1 : 0));
        switch (key) {
        case Key.Up:       currentIndex = currentIndex - 1; root.acceptKey(); break;
        case Key.Down:     currentIndex = currentIndex + 1; root.acceptKey(); break;
        case Key.Home:     currentIndex = 0; root.acceptKey(); break;
        case Key.End:      currentIndex = model.length - 1; root.acceptKey(); break;
        case Key.PageUp:   currentIndex = currentIndex - pg; root.acceptKey(); break;
        case Key.PageDown: currentIndex = currentIndex + pg; root.acceptKey(); break;
        case Key.Enter:    root.accepted(); root.acceptKey(); break;
        }
    }

    onPressed: function(ev) {
        var relRow = ev.y - root.y - (showHeader ? 1 : 0);
        var idx = _scroll + relRow;
        if (relRow >= 0 && idx >= 0 && idx < model.length) currentIndex = idx;
    }
    onWheel: function(ev) {
        if (ev.wheelDelta > 0) currentIndex = currentIndex - 3;
        else if (ev.wheelDelta < 0) currentIndex = currentIndex + 3;
    }
}
