// Default-skin APPEARANCE for Tui.Table — reads the host through the injected
// `host` context property and paints; the canonical C++ TuiTable keeps all
// state/behavior (columns/model/currentIndex, keyboard/mouse nav, scrolling) and
// says how a row and a cell look (rowStyle, cellLook). Compare
// lib/tui/widgets/table.cpp.
import Tui

Item {
    id: root

    readonly property var    hModel:   host ? host.model : []
    readonly property int    hCount:   host ? host.count : 0
    readonly property bool   hShowHdr: host ? host.showHeader : true
    readonly property var    hColumns: host ? host.columns : []
    readonly property string hSep:     host ? host.separator : " "

    // totalWidth() is Q_INVOKABLE: the binding also reads what it depends on.
    contentWidth:  { var _a = hColumns; var _b = hSep; return host ? host.totalWidth() : 0; }
    contentHeight: hCount + (hShowHdr ? 1 : 0)

    onHModelChanged: requestRender()

    // Row -1 is the header; `style` is for what is between the cells.
    function _paintRow(p, line, row, style) {
        var col = 0;
        for (var c = 0; c < host.colDefCount(); ++c) {
            if (c > 0) {
                p.text(col, line, hSep, style.fg, style.bg, style.attrs);
                col += host.separatorWidth();
            }
            var cell = host.cellLook(row, c);
            p.text(col, line, cell.text, cell.fg, cell.bg, cell.attrs);
            col += host.colDefWidth(c);
        }
    }

    onPaintRequested: function(p) {
        if (host.colDefCount() === 0) return;
        var header = hShowHdr ? 1 : 0;
        if (header)
            _paintRow(p, 0, -1, host.cellLook(-1, 0));
        var scroll = host.scrollOffset();
        for (var line = header; line < p.height() && scroll + line - header < hCount; ++line) {
            var row = scroll + line - header;
            _paintRow(p, line, row, host.rowStyle(row));
        }
    }
}
