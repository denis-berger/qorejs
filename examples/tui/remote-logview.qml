import QtQml
import Tui
import Log
import LogView

// A served TUI with a log pane. The client only draws what it gets, so the log is in the document.
//
//   on the device:  qorejs --serve examples/tui/remote-logview.qml
//   from a laptop:  qorejs --remote-ui device-host:4242
//   or here:        qorejs examples/tui/remote-logview.qml
//
// All clients are in one process, and so are their records. A LogView shows only those of its own
// session: `originFilter` is `Log.origin` by default. Connect twice and type; with
// `originFilter: ""` below each pane shows both.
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
            // BBCode.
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

    // So that the pane is never empty.
    Timer {
        interval: 1500; repeat: true; running: true
        onTriggered: Log.get("app").inf("heartbeat", ++root.n)
    }

    Component.onCompleted: {
        // On stderr they would be in the middle of the picture.
        Log.muteChain(true);
        Log.get("app").inf("session up");
        // For the tests.
        if (!served)
            exitTimer.start();
    }

    property Timer exitTimer: Timer { interval: 6000; onTriggered: Qt.exit(0) }

    onKeyPressed: (key, text) => {
        if (text === "q") {
            Log.muteChain(false);
            if (root.served) root.done();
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
