// Pure-QML reimplementation of Tui.Label, built on the base Item.
// A leaf: self-sizes to its text via contentWidth/Height and draws imperatively
// in onPaintRequested. Compare src/tui/widgets/label.cpp — same behavior, no C++.
import Tui 1.0

Item {
    id: root

    property string text: ""
    property int fg: -1   // -1 = terminal default
    property int bg: -1

    contentHeight: 1
    contentWidth: Render.textWidth(text)

    // `p` is the painter parameter of paintRequested(TuiPainter* p).
    onPaintRequested: function(p) {
        if (text.length === 0) return;
        var s = resolveThemed("base", root.fg, root.bg, 0);
        p.text(0, 0, text, s.fg, s.bg, s.attrs);
    }
}
