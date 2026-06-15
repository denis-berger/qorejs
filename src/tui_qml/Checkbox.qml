// Default-skin APPEARANCE for Tui.Checkbox — reads the host widget through the
// injected `host` context property and paints a "[✓] "/"[ ] " indicator (resolved
// toggle glyphs) then the label, reverse-video when the host has active focus.
// The canonical C++ TuiCheckbox keeps all state/behavior (text/checked, Enter/
// Space/mouse -> toggle -> toggled()). Compare src/tui/widgets/checkbox.cpp.
import Tui

Item {
    id: root

    // Live view of the host's state (re-evaluates on the host's NOTIFY signals).
    readonly property string hText:  host ? host.text : ""
    readonly property bool   hCheck: host ? host.checked : false
    readonly property int    hFg:    host ? host.fg : -1
    readonly property int    hBg:    host ? host.bg : -1
    readonly property bool   hFocus: host ? host.activeFocus : false

    contentHeight: 1
    // 5 cells reserved for the indicator block ("[✓]" + trailing space, plus
    // one extra for alignment — matches checkbox.cpp's measure func), then the
    // label drawn at column 4.
    contentWidth: 5 + Render.textWidth(hText)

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
