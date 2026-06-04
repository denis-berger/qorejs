import QtQml 2.15
import Tui 1.0

// A modal popup open from the start; Escape should close it (closeOnEscape).

Screen {
    id: root
    Component.onCompleted: console.log("READY")

    Label { text: "background" }

    Popup {
        id: dlg
        open: true
        width: 20
        height: 4
        closeOnEscape: true
        Button { text: "OK"; focus: true }
        onClosed: { console.log("POPUP_CLOSED"); exit(0) }
    }

    Timer { interval: 5000; running: true; onTriggered: { console.log("TIMEOUT"); exit(1) } }
}
