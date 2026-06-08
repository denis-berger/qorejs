// Pure-QML Button — matches the C++ Tui.Button look: draws "[ text ]" via the
// paint hook, reverse-video when focused. Activates on Enter/Space (via the
// focused item's keyPressed) or mouse press, emitting clicked(). Set
// `focus: true` to make it reachable by Tab, like the C++ examples.
import Tui 1.0

Item {
    id: root

    property string text: ""
    property int fg: -1
    property int bg: -1
    signal clicked()

    contentHeight: 1
    contentWidth: Render.textWidth(text) + 4   // "[ " + text + " ]"

    onPaintRequested: function(p) {
        var s = resolveThemed("base", root.fg, root.bg, 0);
        if (root.activeFocus) s = resolveFocus(s);
        var open = resolvedButtonOpen(), close = resolvedButtonClose();
        p.text(0, 0, open + " " + root.text + " " + close, s.fg, s.bg, s.attrs);
    }

    onKeyPressed: function(key, text) {
        if (key === Key.Enter || key === 32) { root.clicked(); root.acceptKey(); }
    }
    onPressed: function(ev) { root.clicked(); }
}
