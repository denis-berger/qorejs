// Default-skin APPEARANCE for Tui.Progress — reads the host widget through the
// injected `host` context property and paints a fill bar. The canonical C++
// TuiProgress keeps all state (value clamped 0..1, fg/bg, filled/empty chars,
// showPercent). Sub-cell precision with block fill mirrors progress.cpp.
import Tui

Item {
    id: root

    // Live view of the host's state (re-evaluates on the host's NOTIFY signals).
    readonly property real   hValue:  host ? host.value : 0.0
    readonly property int    hFg:     host ? host.fg : -1
    readonly property int    hBg:     host ? host.bg : -1
    readonly property string hFilled: host ? host.filledChar : "█"
    readonly property string hEmpty:  host ? host.emptyChar : "░"
    readonly property bool   hPct:    host ? host.showPercent : false

    contentWidth: 10
    contentHeight: 1

    onHValueChanged: requestRender()
    onHFgChanged: requestRender()
    onHBgChanged: requestRender()
    onHFilledChanged: requestRender()
    onHEmptyChanged: requestRender()
    onHPctChanged: requestRender()

    onPaintRequested: function(p) {
        var w = p.width();
        if (w <= 0) return;
        var base = resolveThemed("base", hFg, hBg, 0);
        var fill = resolveSecondary("accent", base);
        var empty = resolveMuted(base);
        var fcp = hFilled.length > 0 ? hFilled.codePointAt(0) : 32;
        var ecp = hEmpty.length > 0 ? hEmpty.codePointAt(0) : 32;
        // Sub-cell precision: with block fill (█) and a unicode terminal, the
        // boundary cell renders a partial left-block (eighths) so the bar
        // advances 8× finer; else quantize to whole cells. Mirrors progress.cpp.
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
            var pct = Math.round(hValue * 100) + "%";
            var start = Math.floor((w - pct.length) / 2);
            if (start >= 0 && start + pct.length <= w)
                for (var i = 0; i < pct.length; ++i)
                    p.text(start + i, 0, pct.charAt(i), base.fg, base.bg, base.attrs);
        }
    }
}
