import QtQml
import Tui
import Log
import LogView

// Live log viewer: a timer emits records across categories and levels; the
// LogView tails them in color (dbg=grey, inf=default, wrn=yellow, err=red),
// timestamped. It binds to the Log ring via the Log.logged change signal — no
// polling. Press 'q' to quit; it also self-exits after ~6s so it stays
// CI-friendly (test-examples runs it headless).
//
//   qorejs examples/tui/tui-logview.qml
Screen {
    id: root
    property int n: 0

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true

        Label { text: "LogView demo — live log stream ('q' to quit)"; Tui.fillWidth: true }

        LogView {
            Tui.fillWidth: true
            Tui.flexGrow: 1
            focus: true
            border: true
            borderTitle: "log"
            showTime: true
        }
    }

    // A fullscreen LogView owns the terminal, so mute the implicit stderr chain
    // (else each record's raw stderr write smears the alt-screen — plan §7).
    Component.onCompleted: Log.muteChain(true)

    // Emit a record every 250ms, cycling categories and levels.
    Timer {
        interval: 250; running: true; repeat: true
        onTriggered: {
            var cats = ["net", "db", "ui"];
            var log = Log.get(cats[root.n % cats.length]);
            if (root.n % 7 === 0)      log.err("error #" + root.n);
            else if (root.n % 3 === 0) log.wrn("warning #" + root.n);
            else                        log.inf("event #" + root.n);
            root.n++;
        }
    }

    onKeyPressed: if (text === "q") Qt.exit(0)
    Timer { interval: 6000; running: true; onTriggered: Qt.exit(0) }
}
