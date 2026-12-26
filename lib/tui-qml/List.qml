// Default-skin APPEARANCE for Tui.List — reads the host through the injected
// `host` context property and paints; the canonical C++ TuiList keeps all
// state/behavior (model/currentIndex, keyboard/mouse nav, scrolling, prefix).
// A row has the style the host gives it (rowStyle), the current one an explicit
// prefix or the themed Marker glyph. Per-row matched-character highlight
// (highlightRanges) overlays that. Compare
// lib/tui/widgets/list.cpp (the styledText highlight path).
import QtQml
import Tui
import "styled-text.js" as Styled

Item {
    id: root

    readonly property var  hModel:   host ? host.model : []
    readonly property int  hCurrent: host ? host.currentIndex : 0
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

    onPaintRequested: function(p) {
        if (hModel.length === 0) return;

        var markerStr = root._marker;
        var prefW = root._prefW;
        var spaces = " ".repeat(prefW);

        var scroll = host.scrollOffset();

        for (var r = 0; r < p.height(); ++r) {
            var idx = scroll + r;
            if (idx >= hModel.length) break;
            var isSel = (idx === hCurrent);
            var s = host.rowStyle(idx);
            p.text(0, r, isSel ? markerStr : spaces, s.fg, s.bg, s.attrs);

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
            Styled.paint(p, prefW, r, hModel[idx], s.fg, s.bg, s.attrs, spans);
        }
    }
}
