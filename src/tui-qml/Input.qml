// Default-skin APPEARANCE for Tui.Input — reads the host through the injected
// `host` context property and paints the field; the canonical C++ TuiInput
// keeps all state/behavior (text/placeholder/maximumLength/cursorPosition/
// overwriteMode, key + mouse handling, horizontal scroll). The real hardware
// cursor is driven by the host's cursorInfo(); this appearance only paints the
// synthetic cursor cell when the hardware cursor is unavailable. Compare
// src/tui/widgets/input.cpp.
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

    // Input is the first stretchy appearance: it fills the host's space (the
    // host keeps minWidth 3 / height 1) rather than self-measuring.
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

        // Synthetic cursor cell — OR-merges Reverse (overwrite) or Underline
        // (insert) into the cell's attrs, preserving its char/fg/bg. Only when
        // the real terminal cursor is not driving this widget.
        if (hFocus && !host.hardwareCursorActive()) {
            var col = hCursor - scroll;
            if (col >= 0 && col < p.width())
                p.modifyAttrs(col, 0, hOver ? 16 : 8);
        }
    }
}
