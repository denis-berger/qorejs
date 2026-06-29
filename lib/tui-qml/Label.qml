// Default-skin APPEARANCE for Tui.Label — reads the host widget through the
// injected `host` context property and paints its text; the canonical C++
// TuiLabel keeps all state (text/fg/bg/spans). Single-line; compare
// lib/tui/widgets/label.cpp (the styledText paint path).
import Tui

Item {
    id: root

    // Live view of the host's state (re-evaluates on the host's NOTIFY signals).
    readonly property string hText:  host ? host.text  : ""
    readonly property int    hFg:    host ? host.fg    : -1
    readonly property int    hBg:    host ? host.bg    : -1
    // Per-character style overrides: { start, length, fg?, bg?, attrs? } in
    // UTF-16 index space (matches JS string indexing). Honored on the single-
    // line path, mirroring the C++ non-wrap path (wrap is unrendered here).
    readonly property var    hSpans: host ? host.spans : []

    contentHeight: 1
    contentWidth: Render.textWidth(hText)

    onPaintRequested: function(p) {
        if (hText.length === 0) return;
        var s = resolveThemed("base", hFg, hBg, 0);
        _paintStyled(p, 0, 0, hText, s.fg, s.bg, s.attrs, hSpans);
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
