import QtQml
import Tui
import Log
import LogView

// Fixture: emit a few records across categories/levels, show them in a LogView,
// then exit. Drives tests/tui/test-tui-logview.sh (pty-scraped).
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
            borderTitle: "log"
            minLevel: "dbg"
        }
    }

    Component.onCompleted: {
        Log.muteChain(true);   // fullscreen LogView owns the terminal (§7)
        Log.get("net").inf("hello world");
        Log.get("net").wrn("careful now");
        Log.get("db").err("boom");
    }

    // Give the deferred flush (Log.logged → LogView.refresh) a couple of loop
    // turns to land and render, then quit. Qt.exit (not the qorejs exit global)
    // so the fixture also runs under bare qoreml.
    Timer { interval: 400; running: true; onTriggered: Qt.exit(0) }
}
