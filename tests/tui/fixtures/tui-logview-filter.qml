import QtQml
import Tui
import Log
import LogView

// tui-logview.qml with a filter: warnings of the category "net". One record is left.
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
