// Default-skin APPEARANCE for Tui.Label — reads the host widget through the
// injected `host` context property and paints its text; the canonical C++
// TuiLabel keeps all state (text/fg/bg/spans) and says which rows the text has
// (lineRanges). Compare lib/tui/widgets/label.cpp.
import Tui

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
            _paintStyled(p, 0, r, _slice(line), s.fg, s.bg, s.attrs, spans);
        }
    }

    // Mirror of TuiPainter::styledText (lib/tui/tui-painter.cpp): paint `str`
    // at (col,row) over (baseFg,baseBg,baseAttrs), then overlay `spans` — fg/bg
    // apply when >= 0, attrs OR-merged, in UTF-16 index space. Emits maximal
    // same-style runs, advancing the column by display width (Render.textWidth)
    // so wide glyphs stay aligned and surrogate pairs stay together. Empty
    // spans ⇒ one plain p.text() (byte-identical to the pre-spans path).
    function _paintStyled(p, col, row, str, baseFg, baseBg, baseAttrs, spans) {
        var n = str.length;
        if (n === 0) return;
        if (!spans || spans.length === 0) {
            p.text(col, row, str, baseFg, baseBg, baseAttrs);
            return;
        }
        // Per-UTF-16-index style: base, then each span in order.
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
        // Emit maximal runs of identical style; never split a surrogate pair.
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
