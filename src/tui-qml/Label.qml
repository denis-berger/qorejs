// Default-skin APPEARANCE for Tui.Label — reads the host widget through the
// injected `host` context property and paints its text; the canonical C++
// TuiLabel keeps all state (text/fg/bg). Single-line; compare
// src/tui/widgets/label.cpp.
import Tui

Item {
    id: root

    // Live view of the host's state (re-evaluates on the host's NOTIFY signals).
    readonly property string hText: host ? host.text : ""
    readonly property int hFg:    host ? host.fg : -1
    readonly property int hBg:    host ? host.bg : -1

    contentHeight: 1
    contentWidth: Render.textWidth(hText)

    onPaintRequested: function(p) {
        if (hText.length === 0) return;
        var s = resolveThemed("base", hFg, hBg, 0);
        p.text(0, 0, hText, s.fg, s.bg, s.attrs);
    }
}
