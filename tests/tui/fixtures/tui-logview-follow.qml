import QtQml
import Tui
import Log
import LogView

// Fixture: emit far more records than fit in a short LogView, with follow (the
// default) and showTime on. Exercises auto-tail — the newest record must be
// visible and an early one scrolled off — plus the [HH:mm:ss] time column.
// Drives the follow/overflow + showTime assertions in test-tui-logview.sh.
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
