import QtQml
import Tui
import Log
import LogView

// Served Screen with its own log pane — the on-screen half of §6.4, and the only
// place a log viewer can live on the SCREEN seam (the --remote-ui client renders
// ANSI and has no local widget tree). The pane must scope itself to its own
// client WITHOUT the wire log channel being on: it reads Log.origin, which the
// host sets per session. Drives tests/tui/test-serve-logview.sh.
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
