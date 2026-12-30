import QtQml
import Tui
import Log
import LogView

// More records than fit: the last one is there and an early one is not. With showTime.
Screen {
    id: root

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true

        Label { text: "READY" }

        LogView {
            id: lv
            Tui.fillWidth: true
            height: 6           // ~4 content rows inside the border → forces scroll
            border: true
            showTime: true
        }
    }

    Component.onCompleted: {
        Log.muteChain(true);   // fullscreen LogView owns the terminal (§7)
        for (var i = 0; i < 30; ++i)
            Log.get("net").inf("event #" + i);
    }

    Timer { interval: 400; running: true; onTriggered: Qt.exit(0) }
}
