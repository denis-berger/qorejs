// The look of Input. `host` is the widget, which has the state and scrolls: see
// lib/tui/widgets/input.cpp.
import QtQml
import Tui

Item {
    id: root

    readonly property string hText:    host ? host.text : ""
    readonly property string hPlace:   host ? host.placeholderText : ""
    readonly property int    hFg:      host ? host.fg : -1
    readonly property int    hBg:      host ? host.bg : -1
    readonly property int    hCursor:  host ? host.cursorPosition : 0
    readonly property bool   hOver:    host ? host.overwriteMode : false
    readonly property bool   hFocus:   host ? host.activeFocus : false

    // As large as the host, and does not size it.
    Tui.flexGrow: 1

    onHTextChanged:   requestRender()
    onHPlaceChanged:  requestRender()
    onHFgChanged:     requestRender()
    onHBgChanged:     requestRender()
    onHCursorChanged: requestRender()
    onHOverChanged:   requestRender()
    onHFocusChanged:  requestRender()

    onPaintRequested: function(p) {
        if (p.width() <= 0) return;
        var scroll = host.scrollOffset();

        var s = resolveThemed("base", hFg, hBg, 0);
        p.fill(' ', s.fg, s.bg);  // background

        if (hText.length === 0 && hPlace.length > 0) {
            var mu = resolveMuted(s);
            p.text(0, 0, hPlace, mu.fg, mu.bg, mu.attrs);
        } else {
            p.text(0, 0, hText.substring(scroll), s.fg, s.bg, s.attrs);
        }

        // Only when the cursor of the terminal is not here.
        if (hFocus && !host.hardwareCursorActive()) {
            p.modifyAttrs(host.cursorCell(), 0, hOver ? 16 : 8);
        }
    }
}
