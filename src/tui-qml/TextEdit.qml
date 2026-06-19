// Default-skin APPEARANCE for Tui.TextEdit — reads the host through the injected
// `host` context property and paints; the canonical C++ TuiTextEdit keeps all
// state/behavior (multi-line text, cursor row/col, overwrite mode, key + mouse
// handling, vertical scroll). The real hardware cursor is driven by the host's
// cursorInfo(); this appearance only paints the synthetic cursor cell when the
// hardware cursor is unavailable. Compare src/tui/widgets/textedit.cpp.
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

    // lines() is Q_INVOKABLE (no NOTIFY), so the size bindings also read the
    // NOTIFY-backed host.text/lineCount to recompute when the buffer changes.
    contentWidth: {
        var _t = hText;     // re-evaluate on textChanged
        var _n = hRows;     // re-evaluate on lineCountChanged
        var lines = host ? host.lines() : [];
        var max = 0;
        for (var i = 0; i < lines.length; ++i) {
            var w = Render.textWidth(lines[i]);
            if (w > max) max = w;
        }
        return max;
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

        var s = resolveThemed("base", hFg, hBg, 0);
        p.fill(' ', s.fg, s.bg);  // blank the viewport
        for (var r = 0; r < p.height(); ++r) {
            var lineIdx = scroll + r;
            if (lineIdx < lines.length)
                p.text(0, r, lines[lineIdx], s.fg, s.bg, s.attrs);
        }

        // Synthetic cursor cell — OR-merges Reverse (overwrite) or Underline
        // (insert) into the cell's attrs. Only when the real terminal cursor
        // is not driving this widget.
        if (hFocus && !host.hardwareCursorActive()) {
            var visRow = hCRow - scroll;
            if (visRow >= 0 && visRow < p.height()) {
                var col = Render.textWidth(lines[hCRow].substring(0, hCCol));
                if (col >= 0 && col < p.width())
                    p.modifyAttrs(col, visRow, hOver ? 16 : 8);
            }
        }
    }
}
