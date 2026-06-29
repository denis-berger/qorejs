// Default-skin APPEARANCE for Tui.List — reads the host through the injected
// `host` context property and paints; the canonical C++ TuiList keeps all
// state/behavior (model/currentIndex, keyboard/mouse nav, scrolling, prefix).
// Single-select: the current row gets the Selection role + Focus attrs when
// focused, marked with an explicit prefix or the themed Marker glyph. Per-row
// matched-character highlight (highlightRanges) overlays the base. Compare
// lib/tui/widgets/list.cpp (the styledText highlight path).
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
    // Per-row matched-character highlight (index-aligned to model): an array
    // whose element i is an array of UTF-16 indices emphasized in row i, drawn
    // with highlightFg/Bg/Attrs over the row's base. Mirrors list.cpp.
    readonly property var  hHlRanges: host ? host.highlightRanges : []
    readonly property int  hHlFg:     host ? host.highlightFg : -1
    readonly property int  hHlBg:     host ? host.highlightBg : -1
    readonly property int  hHlAttrs:  host ? host.highlightAttrs : 0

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
    onHHlRangesChanged: requestRender()
    onHHlFgChanged:     requestRender()
    onHHlBgChanged:     requestRender()
    onHHlAttrsChanged:  requestRender()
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

            // Matched-character highlight for this row (positions index-aligned
            // to model): each becomes a length-1 span over the row's base style.
            // Mirrors list.cpp's styledText overlay.
            var spans = [];
            if (idx < hHlRanges.length) {
                var pos = hHlRanges[idx];
                for (var pi = 0; pi < pos.length; ++pi)
                    spans.push({ start: pos[pi] | 0, length: 1,
                                 fg: hHlFg, bg: hHlBg, attrs: hHlAttrs });
            }
            _paintStyled(p, prefW, r, hModel[idx], s.fg, s.bg, attrs, spans);
        }
    }

    // Mirror of TuiPainter::styledText (lib/tui/tui-painter.cpp) — see
    // Label.qml for the full rationale. Duplicated verbatim so the two default-
    // skin appearances stay in step with the one C++ implementation.
    function _paintStyled(p, col, row, str, baseFg, baseBg, baseAttrs, spans) {
        var n = str.length;
        if (n === 0) return;
        if (!spans || spans.length === 0) {
            p.text(col, row, str, baseFg, baseBg, baseAttrs);
            return;
        }
        var fg = [], bg = [], at = [];
        for (var i = 0; i < n; ++i) { fg[i] = baseFg; bg[i] = baseBg; at[i] = baseAttrs; }
        for (var k = 0; k < spans.length; ++k) {
            var sp = spans[k];
            var a = Math.max(0, sp.start | 0);
            var b = Math.min(n, (sp.start | 0) + (sp.length | 0));
            var sfg = (sp.fg === undefined) ? -1 : (sp.fg | 0);
            var sbg = (sp.bg === undefined) ? -1 : (sp.bg | 0);
            var sat = (sp.attrs === undefined) ? 0 : (sp.attrs | 0);
            for (var j = a; j < b; ++j) {
                if (sfg >= 0) fg[j] = sfg;
                if (sbg >= 0) bg[j] = sbg;
                at[j] |= sat;
            }
        }
        var curCol = col, i = 0;
        while (i < n) {
            var j = i + 1;
            while (j < n) {
                var lo = str.charCodeAt(j);
                if (lo >= 0xDC00 && lo <= 0xDFFF) { ++j; continue; }   // low surrogate
                if (fg[j] === fg[i] && bg[j] === bg[i] && at[j] === at[i]) { ++j; continue; }
                break;
            }
            var run = str.substring(i, j);
            p.text(curCol, row, run, fg[i], bg[i], at[i]);
            curCol += Render.textWidth(run);
            i = j;
        }
    }
}
