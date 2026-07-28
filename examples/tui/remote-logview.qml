import QtQml
import Tui
import Log
import LogView

// A served TUI with its own log pane — the answer to "how do I see the log in
// the client?" on the SCREEN seam. The `--remote-ui` client is a dumb ANSI
// renderer with no local widget tree, so the viewer goes in the SERVED document:
// it is drawn into the same frame every client already receives.
//
//   on the device:  qorejs --serve examples/tui/remote-logview.qml
//   from a laptop:  qorejs --remote-ui device-host:4242
//
//   or locally:     qorejs examples/tui/remote-logview.qml
//
// The point of the example is `originFilter`. `Log.history()` is the PROCESS
// ring, and `--serve` runs ONE engine per client in ONE process — so an
// unfiltered LogView shows every OTHER client's records too. LogView defaults
// `originFilter` to `Log.origin`, this engine's session, so each client sees only
// its own; nothing here has to pass the session name in. Locally (one engine)
// `Log.origin` is empty and the filter is inert, so the same document behaves
// the way any log viewer does.
//
// Try it: connect twice and type in each client. Each pane shows only its own
// keystrokes. Set `originFilter: ""` below and reconnect to watch them merge.
//
// Quit with q (or Ctrl-C). Dual-mode like remote-dashboard.qml: served, it emits
// `done` and lets the host tear the session down — it must NOT call Qt.quit(),
// which would kill the host for every client.
Screen {
    id: root
    signal done()

    property int n: 0
    readonly property bool served: ttyDevice !== null

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true

        Label {
            Tui.fillWidth: true
            // markup is the BBCode SOURCE (it compiles to text + spans on
            // assignment), not a flag.
            markup: "[b]remote-logview[/]  session: "
                    + (Log.origin.length ? Log.origin : "(local — one engine)")
                    + "   type to log, 'q' to quit"
        }

        LogView {
            Tui.fillWidth: true
            Tui.flexGrow: 1
            focus: true
            border: true
            borderTitle: Log.origin.length ? "log — " + Log.origin : "log"
            showTime: true
            // originFilter: ""   // ← uncomment to watch every session at once
        }
    }

    // A heartbeat, so a pane is never empty, plus one record per keystroke below.
    Timer {
        interval: 1500; repeat: true; running: true
        onTriggered: Log.get("app").inf("heartbeat", ++root.n)
    }

    Component.onCompleted: {
        // A fullscreen Screen owns the terminal: a raw stderr write would corrupt
        // the alt-screen, so records go to the ring / backends / LogView only.
        Log.muteChain(true);
        Log.get("app").inf("session up");
        // Self-exit keeps the example CI-friendly when run locally without a tty.
        if (!served)
            exitTimer.start();
    }

    property Timer exitTimer: Timer { interval: 6000; onTriggered: Qt.exit(0) }

    onKeyPressed: (key, text) => {
        if (text === "q") {
            Log.muteChain(false);
            if (root.served) root.done();      // never Qt.quit() when served
            else Qt.exit(0);
            return;
        }
        if (text.length)
            Log.get("app.keys").inf("key", text);   // dbg is gated off by default
    }
    onInterrupted: {
        Log.muteChain(false);
        if (root.served) root.done(); else Qt.exit(0);
    }
}
