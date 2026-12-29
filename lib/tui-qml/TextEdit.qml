// The look of TextEdit. `host` is the widget, which has the state and scrolls: see
// lib/tui/widgets/textedit.cpp.
import QtQml
import Tui

Item {
    id: root

    readonly property string hText:  host ? host.text : ""
    readonly property int    hRows:  host ? host.lineCount : 0
    readonly property int    hFg:    host ? host.fg : -1
    readonly property int    hBg:    host ? host.bg : -1
    readonly property int    hCRow:  host ? host.cursorRow : 0
    readonly property int    hCCol:  host ? host.cursorCol : 0
    readonly property bool   hOver:  host ? host.overwriteMode : false
    readonly property bool   hFocus: host ? host.activeFocus : false

    // lines() has no signal, so what it depends on is read too.
    contentWidth: {
        var _t = hText;     // re-evaluate on textChanged
        var _n = hRows;     // re-evaluate on lineCountChanged
        var lines = host ? host.lines() : [];
        var max = 0;
        for (var i = 0; i < lines.length; ++i) {
            var w = Render.textWidth(lines[i]);
            if (w > max) max = w;
        }
        return max + 1;     // the cursor behind the longest line
    }
    contentHeight: hRows

    onHTextChanged: { requestRender(); requestLayout(); }
    onHRowsChanged:   requestLayout();
    onHFgChanged:     requestRender();
    onHBgChanged:     requestRender();
    onHCRowChanged:   requestRender();
    onHCColChanged:   requestRender();
    onHOverChanged:   requestRender();
    onHFocusChanged:  requestRender();

    onPaintRequested: function(p) {
        if (p.width() <= 0 || p.height() <= 0) return;

        var lines = host.lines();
        var scroll = host.scrollOffset();
        var left = host.scrollColumn();

        var s = resolveThemed("base", hFg, hBg, 0);
        p.fill(' ', s.fg, s.bg);  // blank the viewport
        for (var r = 0; r < p.height(); ++r) {
            var lineIdx = scroll + r;
            if (lineIdx < lines.length)
                p.text(-left, r, lines[lineIdx], s.fg, s.bg, s.attrs);
        }

        // Only when the cursor of the terminal is not here.
        if (hFocus && !host.hardwareCursorActive()) {
            p.modifyAttrs(host.cursorCell() - left, hCRow - scroll, hOver ? 16 : 8);
        }
    }
}
