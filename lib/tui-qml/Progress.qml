// The look of Progress. `host` is the widget: see lib/tui/widgets/progress.cpp.
import Tui

Item {
    id: root

    readonly property real   hValue:  host ? host.value : 0.0
    readonly property int    hFg:     host ? host.fg : -1
    readonly property int    hBg:     host ? host.bg : -1
    readonly property string hFilled: host ? host.filledChar : "█"
    readonly property string hEmpty:  host ? host.emptyChar : "░"
    readonly property bool   hPct:    host ? host.showPercent : false

    // As wide as the host, which asks for 10 cells.
    Tui.flexGrow: 1
    contentWidth: 10
    contentHeight: 1

    onHValueChanged: requestRender()
    onHFgChanged: requestRender()
    onHBgChanged: requestRender()
    onHFilledChanged: requestRender()
    onHEmptyChanged: requestRender()
    onHPctChanged: requestRender()

    // The character of a cell of the bar. One that takes two cells is none.
    function _barChar(text, standard) {
        if (text.length === 0) return 32;
        var ch = String.fromCodePoint(text.codePointAt(0));
        return Render.textWidth(ch) === 1 ? text.codePointAt(0) : standard;
    }

    onPaintRequested: function(p) {
        var w = p.width();
        if (w <= 0) return;
        var base = resolveThemed("base", hFg, hBg, 0);
        var fill = resolveSecondary("accent", base);
        var empty = resolveMuted(base);
        var fcp = _barChar(hFilled, 0x2588);   // █
        var ecp = _barChar(hEmpty, 0x2591);    // ░
        // With the full block the last cell is filled by eighths, if there is Unicode.
        var exact = Math.max(0, Math.min(1, hValue)) * w;
        var subCell = unicodeGlyphs() && fcp === 0x2588;  // █
        var full, eighths = 0;
        if (subCell) {
            full = Math.floor(exact);
            eighths = Math.round((exact - full) * 8);
            if (eighths >= 8) { full++; eighths = 0; }
        } else {
            full = Math.round(exact);   // whole-cell fallback: round-to-nearest
        }
        if (full > w) full = w;
        for (var c = 0; c < w; ++c) {
            if (c < full) {
                p.cell(c, 0, fcp, fill.fg, fill.bg, fill.attrs);
            } else if (subCell && c === full && eighths > 0) {
                p.cell(c, 0, 0x2590 - eighths, fill.fg, empty.bg, fill.attrs);
            } else {
                p.cell(c, 0, ecp, empty.fg, empty.bg, empty.attrs);
            }
        }
        if (hPct) {
            var filled = Math.round(hValue * w);
            var pct = Math.round(hValue * 100) + "%";
            var start = Math.floor((w - pct.length) / 2);
            if (start >= 0 && start + pct.length <= w)
                for (var i = 0; i < pct.length; ++i) {
                    var s = start + i < filled ? fill : empty;
                    p.text(start + i, 0, pct.charAt(i), s.fg, s.bg, s.attrs);
                }
        }
    }
}
