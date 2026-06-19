// Default-skin APPEARANCE for Tui.Button — reads the host widget through the
// injected `host` context property and paints "[ text ]" (resolved bracket
// glyphs), reverse-video when the host has active focus. The canonical C++
// TuiButton keeps all state/behavior (text/fg/bg, Enter/Space->clicked,
// mouse-press->clicked). Focus is read as host.activeFocus — the appearance
// child itself is not focusable. Compare src/tui/widgets/button.cpp.
import Tui

Item {
    id: root

    // Live view of the host's state (re-evaluates on the host's NOTIFY signals).
    readonly property string hText:  host ? host.text : ""
    readonly property int    hFg:    host ? host.fg : -1
    readonly property int    hBg:    host ? host.bg : -1
    readonly property bool   hFocus: host ? host.activeFocus : false

    contentHeight: 1
    contentWidth: Render.textWidth(hText) + 4   // "[ " + text + " ]"

    onHFocusChanged: requestRender()
    onHFgChanged: requestRender()
    onHBgChanged: requestRender()

    onPaintRequested: function(p) {
        var s = resolveThemed("base", hFg, hBg, 0);
        if (hFocus) s = resolveFocus(s);
        var open = resolvedButtonOpen(), close = resolvedButtonClose();
        p.text(0, 0, open + " " + hText + " " + close, s.fg, s.bg, s.attrs);
    }
}
