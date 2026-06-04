import QtQml 2.15
import Tui 1.0

Screen {
    id: root

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true
        padding: 1

        Label { text: "Log viewer (scroll with Up/Down/PgUp/PgDn)"; Tui.fillWidth: true }

        ScrollView {
            id: sv
            focus: true
            Tui.fillWidth: true
            Tui.flexGrow: 1
            contentHeight: 40
            border: true
            borderTitle: "log"

            Vbox {
                Repeater {
                    model: 40
                    delegate: Label {
                        text: "[" + (index < 10 ? "0" : "") + index + "] " +
                              (index % 5 === 0 ? "ERROR: connection timeout" :
                               index % 3 === 0 ? "WARN: retrying request" :
                               "INFO: processed event #" + (index * 17 + 42))
                        Tui.fillWidth: true
                    }
                }
            }
        }

        Label {
            text: "Line " + (sv.scrollY + 1) + " / 40"
            Tui.fillWidth: true
        }
    }
}
