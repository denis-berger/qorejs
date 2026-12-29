// The look of List. `host` is the widget, which has the state, scrolls and says how a row looks
// (rowStyle()): see lib/tui/widgets/list.cpp.
import QtQml
import Tui
import "styled-text.js" as Styled

Item {
    id: root

    readonly property var  hModel:   host ? host.model : []
    readonly property int  hCurrent: host ? host.currentIndex : 0
    readonly property var  hHlRanges: host ? host.highlightRanges : []
    readonly property int  hHlFg:     host ? host.highlightFg : -1
    readonly property int  hHlBg:     host ? host.highlightBg : -1
    readonly property int  hHlAttrs:  host ? host.highlightAttrs : 0

    // The marker of the theme takes as many cells as the default prefix.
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

            // One span for each character that is to be highlighted.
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
