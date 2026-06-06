// Pure-QML reimplementation of Tui.Progress, built on the base Item.
// Fills `value` (0..1) of its width with filledChar, the rest with emptyChar;
// optionally overlays a centered NN% label. Compare src/tui/widgets/progress.cpp.
import Tui 1.0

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
        var filledCols = Math.round(root.value * w);
        // Use only the first codepoint of each char, one cell per column —
        // mirrors progress.cpp's firstCodepoint()/p->cell() (a multi-codepoint
        // string must not bleed past its single column).
        var fcp = root.filledChar.length > 0 ? root.filledChar.codePointAt(0) : 32;
        var ecp = root.emptyChar.length > 0 ? root.emptyChar.codePointAt(0) : 32;
        for (var c = 0; c < w; ++c) {
            var on = c < filledCols;
            p.cell(c, 0, on ? fcp : ecp, root.fg, root.bg);
        }
        if (root.showPercent) {
            var pct = Math.round(root.value * 100) + "%";
            var start = Math.floor((w - pct.length) / 2);
            if (start >= 0 && start + pct.length <= w)
                for (var i = 0; i < pct.length; ++i)
                    p.text(start + i, 0, pct.charAt(i), root.fg, root.bg);
        }
    }
}
