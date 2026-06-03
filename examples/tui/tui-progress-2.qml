import QtQml 2.15
import Tui 1.0

Screen {
    Vbox {
        padding: 1

        Label { text: "Downloading firmware..." }

        Progress {
            id: prog
            value: 0
            Tui.fillWidth: true
            showPercent: true
        }

        Label { text: Math.round(prog.value * 100) + "% complete" }
    }

    Timer {
        interval: 50; running: true; repeat: true
        onTriggered: {
            prog.value += 0.02;
            if (prog.value >= 1.0) {
                running = false;
                Qt.quit();
            }
        }
    }
}
