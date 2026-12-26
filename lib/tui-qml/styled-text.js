// Mirror of TuiPainter::styledText (lib/tui/tui-painter.cpp) for Label.qml and List.qml. No
// `.pragma library`: `Render` comes from the file that imports this.

// Draws `str` at (col, row) in the base style, with `spans` ({ start, length, fg, bg, attrs },
// counted in UTF-16 units) on top, later ones over earlier ones.
function paint(p, col, row, str, baseFg, baseBg, baseAttrs, spans) {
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
