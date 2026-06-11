import QtQml 2.15
import Tui 1.0

Screen {
    id: root

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true
        padding: 1

        Label { text: "Dashboard (3-column grid)"; Tui.fillWidth: true }

        Grid {
            columns: 3
            spacing: 1
            Tui.fillWidth: true
            Tui.flexGrow: 1

            Vbox {
                Label { text: "── CPU ──" }
                Hbox {
                    Spinner { style: Spinner.Dots }
                    Label { text: " 42%" }
                }
            }
            Vbox {
                Label { text: "── MEM ──" }
                Progress { value: 0.67; showPercent: true; Tui.fillWidth: true }
            }
            Vbox {
                Label { text: "── DISK ─" }
                Progress { value: 0.23; showPercent: true; Tui.fillWidth: true }
            }
            Vbox {
                Label { text: "── NET ──" }
                Label { text: "  ↑ 1.2 MB/s" }
            }
            Vbox {
                Label { text: "── SWAP ─" }
                Progress { value: 0.05; showPercent: true; Tui.fillWidth: true }
            }
            Vbox {
                Label { text: "── LOAD ─" }
                Label { text: "  0.45 0.32 0.28" }
            }
        }

        Label { text: "Press Ctrl-C to exit"; Tui.fillWidth: true }
    }
}
