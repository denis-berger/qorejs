// Default-skin APPEARANCE for Tui.Label — reads the host widget through the
// injected `host` context property and paints its text; the canonical C++
// TuiLabel keeps all state (text/fg/bg/spans) and says which rows the text has
// (lineRanges). Compare lib/tui/widgets/label.cpp.
import Tui
import "styled-text.js" as Styled

Item {
    id: root

    // Live view of the host's state (re-evaluates on the host's NOTIFY signals).
    readonly property string hText:  host ? host.text  : ""
    readonly property int    hFg:    host ? host.fg    : -1
    readonly property int    hBg:    host ? host.bg    : -1
    // Per-character style overrides: { start, length, fg?, bg?, attrs? } in
    // UTF-16 index space (matches JS string indexing).
    readonly property var    hSpans: host ? host.spans : []
    readonly property bool   hWrap:  host ? host.wrap  : false

    // { start, length } of each row: with `wrap` as many as the width asks for, which
    // is known after the layout.
    readonly property var _lines: { var _t = hText; return host ? host.lineRanges(0) : []; }
    readonly property var _rows: {
        var _t = hText;
        return host && hWrap ? host.lineRanges(root.width) : _lines;
    }

    contentHeight: _rows.length
    contentWidth: {
        var max = 0;
        for (var i = 0; i < _lines.length; ++i)
            max = Math.max(max, Render.textWidth(_slice(_lines[i])));
        return max;
    }
    Tui.flexShrink: hWrap ? 1 : 0

    function _slice(line) { return hText.substring(line.start, line.start + line.length); }

    onPaintRequested: function(p) {
        var s = resolveThemed("base", hFg, hBg, 0);
        for (var r = 0; r < _rows.length && r < p.height(); ++r) {
            var line = _rows[r];
            var spans = [];
            for (var i = 0; i < hSpans.length; ++i)      // in the terms of this row
                spans.push(Object.assign({}, hSpans[i], { start: hSpans[i].start - line.start }));
            Styled.paint(p, 0, r, _slice(line), s.fg, s.bg, s.attrs, spans);
        }
    }
}
