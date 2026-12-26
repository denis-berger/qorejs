// Default-skin APPEARANCE for Tui.Spinner — reads the host widget through the
// injected `host` context property and paints the current animation frame. The
// canonical C++ TuiSpinner owns the QTimer and the frame index (advancing every
// `interval` ms); the appearance just paints what the host says (frameText).
// No Timer here — the host drives both animation and repaint. Compare
// lib/tui/widgets/spinner.cpp.
import Tui

Item {
    id: root

    // Live view of the host's state (re-evaluates on the host's NOTIFY signals).
    readonly property int hStyle: host ? host.style : 0
    readonly property int hFrame: host ? host.frameIndex : 0
    readonly property int hFg:    host ? host.fg : -1
    readonly property int hBg:    host ? host.bg : -1

    contentWidth: 1
    contentHeight: 1

    onHFrameChanged: requestRender()
    onHStyleChanged: requestRender()
    onHFgChanged: requestRender()
    onHBgChanged: requestRender()

    onPaintRequested: function(p) {
        var base = resolveThemed("base", hFg, hBg, 0);
        var acc = resolveSecondary("accent", base);
        p.text(0, 0, host.frameText(), acc.fg, acc.bg, acc.attrs);
    }
}
