// Pure-QML reimplementation of Tui.Checkbox, built on the base Item.
// Draws a 4-cell "[✓] "/"[ ] " indicator then the label at column 4, reverse-
// video when focused. Toggles on Enter/Space (consuming the key) or mouse
// press. Compare src/tui/widgets/checkbox.cpp — same behavior, no C++.
import Tui 1.0

Item {
    id: root

    property string text: ""
    property bool checked: false
    property int fg: -1
    property int bg: -1
    signal toggled()

    contentHeight: 1
    // 5 cells reserved for the indicator block ("[✓]" + trailing space, plus
    // one extra for alignment — matches checkbox.cpp's measure func), then the
    // label drawn at column 4.
    contentWidth: 5 + Render.textWidth(text)

    function toggle() { checked = !checked; toggled(); }

    onCheckedChanged: requestRender()

    onPaintRequested: function(p) {
        var attrs = root.activeFocus ? 16 : 0; // 16 = AttrReverse
        var indicator = (root.checked ? "[✓]" : "[ ]") + " ";
        p.text(0, 0, indicator, root.fg, root.bg, attrs); // always 4 cells
        p.text(4, 0, root.text, root.fg, root.bg, attrs);
    }

    onKeyPressed: function(key, text) {
        if (key === Key.Enter || key === 32) { root.toggle(); root.acceptKey(); }
    }
    onPressed: function(ev) { root.toggle(); }
}
