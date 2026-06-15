// Default-skin APPEARANCE for Tui.Table — reads the host through the injected
// `host` context property and paints; the canonical C++ TuiTable keeps all
// state/behavior (columns/model/currentIndex, keyboard/mouse nav, scrolling,
// separator). Header uses the Header role (explicit headerFg/Bg > role > base,
// Bold fallback); the current row uses Selection + Focus attrs when focused.
// Per-column clip mirrors table.cpp clipToCells. Compare src/tui/widgets/table.cpp.
import QtQml
import Tui

Item {
    id: root

    readonly property var    hModel:   host ? host.model : []
    readonly property int    hCurrent: host ? host.currentIndex : 0
    readonly property int    hCount:   host ? host.count : 0
    readonly property bool   hShowHdr: host ? host.showHeader : true
    readonly property var    hColumns: host ? host.columns : []
    readonly property string hSep:     host ? host.separator : " "
    readonly property int    hFg:      host ? host.fg : -1
    readonly property int    hBg:      host ? host.bg : -1
    readonly property int    hSelFg:   host ? host.selectedFg : -1
    readonly property int    hSelBg:   host ? host.selectedBg : -1
    readonly property int    hHeadFg:  host ? host.headerFg : -1
    readonly property int    hHeadBg:  host ? host.headerBg : -1
    readonly property bool   hFocus:   host ? host.activeFocus : false

    // totalWidth()/count() come from Q_INVOKABLE; the size bindings also read
    // the NOTIFY-backed columns/separator/count/showHeader so they recompute.
    contentWidth:  { var _a = hColumns; var _b = hSep; return host ? host.totalWidth() : 0; }
    contentHeight: hCount + (hShowHdr ? 1 : 0)

    onHCurrentChanged: requestRender()
    onHFgChanged:      requestRender()
    onHBgChanged:      requestRender()
    onHSelFgChanged:   requestRender()
    onHSelBgChanged:   requestRender()
    onHHeadFgChanged:  requestRender()
    onHHeadBgChanged:  requestRender()
    onHFocusChanged:   requestRender()
    Connections {
        target: host
        function onColumnsChanged() { root.requestLayout(); }
        function onModelChanged()   { root.requestLayout(); }
        function onSeparatorChanged() { root.requestLayout(); }
        function onShowHeaderChanged() { root.requestLayout(); }
    }

    // Truncate to at most `max` terminal columns (drops a wide char straddling
    // the edge), mirroring table.cpp clipToCells for parity.
    function _clip(s, max) {
        if (max <= 0 || s === undefined || s === null) return "";
        s = "" + s;
        var w = 0, out = "";
        for (var i = 0; i < s.length; ++i) {
            var cw = Render.textWidth(s.charAt(i));
            if (cw === 0) continue;
            if (w + cw > max) break;
            w += cw; out += s.charAt(i);
        }
        return out;
    }

    onPaintRequested: function(p) {
        var numCols = host.colDefCount();
        if (numCols === 0) return;

        var base = resolveThemed("base", hFg, hBg, 0);

        // Header: 3-tier fallback (explicit prop > Header role > base); attrs
        // from the role, falling back to Bold (matches table.cpp).
        var hd = resolveRole("header");
        var hdrFg = hHeadFg >= 0 ? hHeadFg : (hd.fg >= 0 ? hd.fg : base.fg);
        var hdrBg = hHeadBg >= 0 ? hHeadBg : (hd.bg >= 0 ? hd.bg : base.bg);
        var hdrAttrs = hd.attrs ? hd.attrs : 1;   // AttrBold

        // Selection + Focus (same pattern as List).
        var sel = resolveThemed("selection", hSelFg, hSelBg, 0);
        var f   = resolveRole("focus");
        var focusAttrs = (f.fg >= 0 || f.bg >= 0 || f.attrs) ? f.attrs : 16;

        var sepW = host.separatorWidth();
        var scroll = host.scrollOffset();

        var dataStart = 0;
        if (hShowHdr) {
            var col = 0;
            for (var c = 0; c < numCols; ++c) {
                var cw = host.colDefWidth(c);
                if (c > 0) { p.text(col, 0, hSep, hdrFg, hdrBg, hdrAttrs); col += sepW; }
                p.text(col, 0, _clip(host.colDefHeader(c), cw), hdrFg, hdrBg, hdrAttrs);
                col += cw;
            }
            dataStart = 1;
        }
        var visibleRows = p.height() - dataStart;
        for (var r = 0; r < visibleRows; ++r) {
            var idx = scroll + r;
            if (idx >= hModel.length) break;
            var isSel = (idx === hCurrent);
            var s = isSel ? sel : base;
            var attrs = s.attrs;
            if (isSel && hFocus) attrs |= focusAttrs;
            var row = hModel[idx] || {};
            var cc = 0, rowRow = dataStart + r;
            for (var k = 0; k < numCols; ++k) {
                var kw = host.colDefWidth(k);
                if (k > 0) { p.text(cc, rowRow, hSep, s.fg, s.bg, attrs); cc += sepW; }
                p.text(cc, rowRow, _clip(row[host.colDefKey(k)], kw), s.fg, s.bg, attrs);
                cc += kw;
            }
        }
    }
}
