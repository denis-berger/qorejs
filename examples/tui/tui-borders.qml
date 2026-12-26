import QtQml
import Tui

// Bordered panels — dashboard-style layout with titled borders.

Screen {
    id: root

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true
        border: true
        borderTitle: "System Monitor"

        Hbox {
            Tui.fillWidth: true
            Tui.flexGrow: 1

            Vbox {
                Tui.fillHeight: true
                Tui.flexGrow: 1
                border: true
                borderTitle: "CPU"

                Label { text: "Usage:" }
                Progress { Tui.fillWidth: true; value: 0.42; showPercent: true }
                Label { text: "" }
                Label { text: "Load: 1.23" }
            }

            Vbox {
                Tui.fillHeight: true
                Tui.flexGrow: 1
                border: true
                borderTitle: "Memory"

                Label { text: "Used:" }
                Progress { Tui.fillWidth: true; value: 0.78; showPercent: true; fg: 0xFF8800 }
                Label { text: "" }
                Label { text: "2.5 / 3.2 GB" }
            }
        }

        Vbox {
            Tui.fillWidth: true
            border: true
            borderTitle: "Disk"

            Label { text: "/: 45% used (22 GB free)" }
            Label { text: "/home: 12% used (180 GB free)" }
        }
    }

    onInterrupted: Qt.quit()
    Timer { interval: 120000; running: true; onTriggered: Qt.quit() }
}
