// The gallery of Tui, the terminal side of qorejs, in a page. Gallery.qml is
// examples/tui/tui-gallery.qml as it is, which in a terminal needs nothing else.
import QtQml
import Wui

Page {
    title: "Tui gallery"

    Terminal {
        id: terminal
        css: ({ position: "fixed", inset: "0", height: "auto", font: "13px/16px monospace" })
        attrs: ({ "aria-label": "Gallery" })
    }
    Gallery { ttyDevice: terminal.device }

    Component.onCompleted: terminal.focus()
}
