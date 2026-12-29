// The look of Checkbox. `host` is the widget: see lib/tui/widgets/checkbox.cpp.
import Tui

Item {
    id: root

    readonly property string hText:  host ? host.text : ""
    readonly property bool   hCheck: host ? host.checked : false
    readonly property int    hFg:    host ? host.fg : -1
    readonly property int    hBg:    host ? host.bg : -1
    readonly property bool   hFocus: host ? host.activeFocus : false

    contentHeight: 1
    contentWidth: 4 + Render.textWidth(hText)   // "[✓] " + label

    onHCheckChanged: requestRender()
    onHFocusChanged: requestRender()
    onHFgChanged: requestRender()
    onHBgChanged: requestRender()

    onPaintRequested: function(p) {
        var s = resolveThemed("base", hFg, hBg, 0);
        if (hFocus) s = resolveFocus(s);
        var indicator = (hCheck ? resolvedToggleOn() : resolvedToggleOff()) + " ";
        p.text(0, 0, indicator, s.fg, s.bg, s.attrs);
        p.text(Render.textWidth(indicator), 0, hText, s.fg, s.bg, s.attrs);
    }
}
