// Pure-QML reimplementation of Tui.Label, built on the Paintable primitive.
// A leaf: self-sizes to its text via contentWidth/Height and draws imperatively
// in onPaintRequested. Compare src/tui/widgets/label.cpp — same behavior, no C++.
import Tui 1.0

Paintable {
    id: root

    property string text: ""
    property int fg: -1   // -1 = terminal default
    property int bg: -1

    contentHeight: 1
    contentWidth: Render.textWidth(text)

    // `p` is the painter parameter of paintRequested(TuiPainter* p).
    onPaintRequested: function(p) { if (text.length > 0) p.text(0, 0, text, fg, bg); }
}
