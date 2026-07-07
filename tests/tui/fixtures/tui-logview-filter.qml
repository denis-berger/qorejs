import QtQml
import Tui
import Log
import LogView

// Fixture: same records as tui-logview.qml, but the LogView filters to
// warnings-and-above AND category "net" — so only the "net" WRN line survives
// (the "net" INF is below level; the "db" ERR is the wrong category). Drives the
// filter assertions in tests/tui/test-tui-logview.sh.
Screen {
    id: root

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true

        Label { text: "READY" }

        LogView {
            id: lv
            Tui.fillWidth: true
            Tui.flexGrow: 1
            border: true
            categoryFilter: "net"
            minLevel: "wrn"
        }
    }

    Component.onCompleted: {
        Log.muteChain(true);   // fullscreen LogView owns the terminal (§7)
        Log.get("net").inf("hidden by level");
        Log.get("net").wrn("kept net warning");
        Log.get("db").err("hidden by category");
    }

    Timer { interval: 400; running: true; onTriggered: Qt.exit(0) }
}
