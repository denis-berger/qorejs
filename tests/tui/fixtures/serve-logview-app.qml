import QtQml
import Tui
import Log
import LogView

// For test-serve-logview.sh: a LogView that shows only its own session (Log.origin), without the
// setting that sends the log to the client.
Screen {
    id: screen
    signal done()

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true

        Label { text: "PANE " + (Log.origin.length ? Log.origin : "none") }

        LogView {
            Tui.fillWidth: true
            Tui.flexGrow: 1
            border: true
        }
    }

    Component.onCompleted: Log.muteChain(true)

    onKeyPressed: (key, text) => {
        if (text === "q") { Log.muteChain(false); screen.done(); }
        else if (text.length) Log.get("keys").inf("KEY" + text);
    }
    onInterrupted: { Log.muteChain(false); screen.done(); }
}
