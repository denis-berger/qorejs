// Default-skin APPEARANCE for Tui.Tree — reads the host through the injected
// `host` context property and paints; the C++ TuiTree keeps all state/behavior
// (flatten-on-expand, arrow navigation, activate). Each visible row is
// indent + expand/collapse glyph (▾/▸, or -/+ in ASCII) + label; the cursor row
// uses the Selection role plus Focus attrs when focused. Compare
// src/tui/widgets/tree.cpp.
import QtQml
import Tui

Item {
    id: root

    readonly property int  hCurrent: host ? host.currentIndex : 0
    readonly property int  hIndent:  host ? host.indent : 2
    readonly property int  hCount:   host ? host.count : 0
    readonly property int  hFg:      host ? host.fg : -1
    readonly property int  hBg:      host ? host.bg : -1
    readonly property int  hSelFg:   host ? host.selectedFg : -1
    readonly property int  hSelBg:   host ? host.selectedBg : -1
    readonly property bool hFocus:   host ? host.activeFocus : false

    contentHeight: hCount
    contentWidth: {
        var _ = hCount;   // re-evaluate when the visible set changes
        var rows = host ? host.visibleRows() : [];
        var max = 0;
        for (var i = 0; i < rows.length; ++i) {
            var w = Render.textWidth(_rowText(rows[i]));
            if (w > max) max = w;
        }
        return max;
    }

    onHCurrentChanged: requestRender()
    Connections {
        target: host
        function onExpandedChanged() { root.requestLayout(); }
        function onCountChanged() { root.requestLayout(); }
        function onModelChanged() { root.requestLayout(); }
    }

    function _rowText(row) {
        var s = " ".repeat(row.depth * hIndent);
        if (row.hasChildren)
            s += (row.expanded ? (unicodeGlyphs() ? "▾" : "-")
                               : (unicodeGlyphs() ? "▸" : "+")) + " ";
        else
            s += "  ";
        return s + row.label;
    }

    onPaintRequested: function(p) {
        var rows = host.visibleRows();
        if (rows.length === 0) return;

        var base = resolveThemed("base", hFg, hBg, 0);
        var sel  = resolveThemed("selection", hSelFg, hSelBg, 0);
        var f    = resolveRole("focus");
        var focusAttrs = (f.fg >= 0 || f.bg >= 0 || f.attrs) ? f.attrs : 16;
        var scroll = host.scrollOffset();

        for (var r = 0; r < p.height(); ++r) {
            var idx = scroll + r;
            if (idx >= rows.length) break;
            var isCur = (idx === hCurrent);
            var s = isCur ? sel : base;
            var attrs = s.attrs;
            if (isCur && hFocus) attrs |= focusAttrs;
            p.text(0, r, _rowText(rows[idx]), s.fg, s.bg, attrs);
        }
    }
}
