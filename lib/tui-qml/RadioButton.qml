// The look of RadioButton. `host` is the widget: see lib/tui/widgets/radio.cpp.
import Tui

Item {
    id: root

    readonly property string hText:  host ? host.text : ""
    readonly property bool   hCheck: host ? host.checked : false
    readonly property bool   hHigh:  host ? host.highlighted : false
    readonly property int    hFg:    host ? host.fg : -1
    readonly property int    hBg:    host ? host.bg : -1

    contentHeight: 1
    contentWidth: 4 + Render.textWidth(hText)   // "(•) " + label

    onHCheckChanged: requestRender()
    onHHighChanged: requestRender()
    onHFgChanged: requestRender()
    onHBgChanged: requestRender()

    function _glyph() {
        if (hCheck) return unicodeGlyphs() ? "(•)" : "(*)";   // (•) / (*)
        return "( )";
    }

    onPaintRequested: function(p) {
        var s = resolveThemed("base", hFg, hBg, 0);
        if (hHigh) s = resolveFocus(s);
        var ind = _glyph() + " ";
        p.text(0, 0, ind, s.fg, s.bg, s.attrs);
        p.text(4, 0, hText, s.fg, s.bg, s.attrs);
    }
}
