// The look of Button. `host` is the widget, which has the state and takes the keys: see
// lib/tui/widgets/button.cpp.
import Tui

Item {
    id: root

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
