// Pure-QML reimplementation of Tui.Progress, built on the base Item.
// Fills `value` (0..1) of its width with filledChar, the rest with emptyChar;
// optionally overlays a centered NN% label. Compare src/tui/widgets/progress.cpp.
import Tui

Item {
    id: root

    property real value: 0.0          // clamped 0..1 in onValueChanged
    property int fg: -1
    property int bg: -1
    property string filledChar: "█"
    property string emptyChar: "░"
    property bool showPercent: false

    contentWidth: 10
    contentHeight: 1

    onValueChanged: { var v = Math.max(0, Math.min(1, value)); if (v !== value) { value = v; return; } requestRender(); }

    onPaintRequested: function(p) {
        var w = p.width();
        if (w <= 0) return;
        var base = resolveThemed("base", root.fg, root.bg, 0);
        var fill = resolveSecondary("accent", base);
        var empty = resolveMuted(base);
        var fcp = root.filledChar.length > 0 ? root.filledChar.codePointAt(0) : 32;
        var ecp = root.emptyChar.length > 0 ? root.emptyChar.codePointAt(0) : 32;
        // Sub-cell precision: with block fill (█) and a unicode terminal, the
        // boundary cell renders a partial left-block (eighths) so the bar
        // advances 8× finer; else quantize to whole cells. Mirrors progress.cpp.
        var exact = Math.max(0, Math.min(1, root.value)) * w;
        var subCell = root.unicodeGlyphs() && fcp === 0x2588;  // █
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
        if (root.showPercent) {
            var pct = Math.round(root.value * 100) + "%";
            var start = Math.floor((w - pct.length) / 2);
            if (start >= 0 && start + pct.length <= w)
                for (var i = 0; i < pct.length; ++i)
                    p.text(start + i, 0, pct.charAt(i), base.fg, base.bg, base.attrs);
        }
    }
}
