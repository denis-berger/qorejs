// Default-skin APPEARANCE for Tui.SelectionList — reads the host through the
// injected `host` context property and paints; the C++ TuiSelectionList keeps
// all state/behavior (cursor, Space toggles, scrolling). Per-row checkbox
// glyph "[x] "/"[ ] " then the label; the cursor row uses the Selection role
// plus Focus attrs when focused. Compare src/tui/widgets/selectionlist.cpp.
import QtQml
import Tui

Item {
    id: root

    readonly property var  hModel:   host ? host.model : []
    readonly property int  hCurrent: host ? host.currentIndex : 0
    readonly property int  hFg:      host ? host.fg : -1
    readonly property int  hBg:      host ? host.bg : -1
    readonly property int  hSelFg:   host ? host.selectedFg : -1
    readonly property int  hSelBg:   host ? host.selectedBg : -1
    readonly property bool hFocus:   host ? host.activeFocus : false

    contentHeight: hModel.length
    contentWidth: {
        var max = 0;
        for (var i = 0; i < hModel.length; ++i) {
            var w = 4 + Render.textWidth(hModel[i]);   // "[x] " + label
            if (w > max) max = w;
        }
        return max;
    }

    onHCurrentChanged: requestRender()
    Connections {
        target: host
        function onSelectionChanged() { root.requestRender(); }
        function onModelChanged() { root.requestLayout(); }
    }

    onPaintRequested: function(p) {
        if (hModel.length === 0) return;

        var on  = resolvedToggleOn();
        var off = resolvedToggleOff();
        var base = resolveThemed("base", hFg, hBg, 0);
        var sel  = resolveThemed("selection", hSelFg, hSelBg, 0);
        var f    = resolveRole("focus");
        var focusAttrs = (f.fg >= 0 || f.bg >= 0 || f.attrs) ? f.attrs : 16;
        var scroll = host.scrollOffset();

        for (var r = 0; r < p.height(); ++r) {
            var idx = scroll + r;
            if (idx >= hModel.length) break;
            var glyph = (host.isSelected(idx) ? on : off) + " ";
            var isCur = (idx === hCurrent);
            var s = isCur ? sel : base;
            var attrs = s.attrs;
            if (isCur && hFocus) attrs |= focusAttrs;
            p.text(0, r, glyph, s.fg, s.bg, attrs);
            p.text(4, r, hModel[idx], s.fg, s.bg, attrs);
        }
    }
}
