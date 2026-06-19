// Default-skin APPEARANCE for Tui.List — reads the host through the injected
// `host` context property and paints; the canonical C++ TuiList keeps all
// state/behavior (model/currentIndex, keyboard/mouse nav, scrolling, prefix).
// Single-select: the current row gets the Selection role + Focus attrs when
// focused, marked with an explicit prefix or the themed Marker glyph. Compare
// src/tui/widgets/list.cpp.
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

    // The selection marker: an explicit `prefix` wins; otherwise the Marker
    // glyph role + a space (so it occupies the same cell width as the default
    // "> " prefix and the text column never shifts). Mirrors list.cpp.
    readonly property string _marker: host
        ? (host.prefixIsExplicit() ? host.prefix : (resolvedMarker() + " "))
        : ""
    readonly property int _prefW: Render.textWidth(_marker)

    contentHeight: hModel.length
    contentWidth: {
        var max = 0;
        for (var i = 0; i < hModel.length; ++i) {
            var w = _prefW + Render.textWidth(hModel[i]);
            if (w > max) max = w;
        }
        return max;
    }

    onHCurrentChanged: requestRender()
    onHFgChanged:      requestRender()
    onHBgChanged:      requestRender()
    onHSelFgChanged:   requestRender()
    onHSelBgChanged:   requestRender()
    onHFocusChanged:   requestRender()
    Connections {
        target: host
        function onModelChanged() { root.requestLayout(); }
        function onPrefixChanged() { root.requestLayout(); }
    }

    onPaintRequested: function(p) {
        if (hModel.length === 0) return;

        var markerStr = root._marker;
        var prefW = root._prefW;
        var spaces = " ".repeat(prefW);

        // Three-role resolution (mirrors list.cpp exactly).
        var base = resolveThemed("base", hFg, hBg, 0);
        var sel  = resolveThemed("selection", hSelFg, hSelBg, 0);
        var f    = resolveRole("focus");
        var focusAttrs = (f.fg >= 0 || f.bg >= 0 || f.attrs) ? f.attrs : 16;
        var scroll = host.scrollOffset();

        for (var r = 0; r < p.height(); ++r) {
            var idx = scroll + r;
            if (idx >= hModel.length) break;
            var isSel = (idx === hCurrent);
            var s = isSel ? sel : base;
            var attrs = s.attrs;
            if (isSel && hFocus) attrs |= focusAttrs;
            p.text(0, r, isSel ? markerStr : spaces, s.fg, s.bg, attrs);
            p.text(prefW, r, hModel[idx], s.fg, s.bg, attrs);
        }
    }
}
