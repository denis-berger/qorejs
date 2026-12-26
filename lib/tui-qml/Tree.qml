// Default-skin APPEARANCE for Tui.Tree — reads the host through the injected
// `host` context property and paints; the C++ TuiTree keeps all state/behavior
// (flatten-on-expand, arrow navigation, activate). Each visible row is
// indent + expand/collapse glyph (▾/▸, or -/+ in ASCII) + label, in the style the
// host gives it (rowStyle). Compare lib/tui/widgets/tree.cpp.
import QtQml
import Tui

Item {
    id: root

    readonly property int hIndent: host ? host.indent : 2
    // visibleRows() is Q_INVOKABLE (no NOTIFY).
    property var _rows: host ? host.visibleRows() : []

    contentHeight: _rows.length
    contentWidth: {
        var max = 0;
        for (var i = 0; i < _rows.length; ++i)
            max = Math.max(max, _rows[i].depth * hIndent + 2 + Render.textWidth(_rows[i].label));
        return max;
    }

    Connections {
        target: host
        function onExpandedChanged() { root._rows = host.visibleRows(); }
        function onModelChanged()    { root._rows = host.visibleRows(); }
    }

    function _rowText(row) {
        var glyph = " ";
        if (row.hasChildren)
            glyph = row.expanded ? (unicodeGlyphs() ? "▾" : "-") : (unicodeGlyphs() ? "▸" : "+");
        return " ".repeat(row.depth * hIndent) + glyph + " " + row.label;
    }

    onPaintRequested: function(p) {
        var scroll = host.scrollOffset();
        for (var r = 0; r < p.height() && scroll + r < _rows.length; ++r) {
            var s = host.rowStyle(scroll + r);
            p.text(0, r, _rowText(_rows[scroll + r]), s.fg, s.bg, s.attrs);
        }
    }
}
