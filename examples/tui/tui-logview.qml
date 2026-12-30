import QtQml
import Tui
import Log
import LogView

// A log that grows, in a LogView:
//
//   qorejs examples/tui/tui-logview.qml
//
// "q" ends it, or 6 seconds, for the tests.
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

    // On stderr the records would be in the middle of the picture.
    Component.onCompleted: Log.muteChain(true)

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
