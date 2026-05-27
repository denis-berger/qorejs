import QtQml 2.15
import Tui 1.0

Screen {
    id: root

    Vbox {
        Tui.fillWidth: true
        padding: 1

        Hbox {
            Spinner { style: "dots" }
            Label { text: " Loading configuration..." }
        }
        Hbox {
            Spinner { style: "line"; interval: 120 }
            Label { text: " Compiling assets..." }
        }
        Hbox {
            Spinner { style: "box"; interval: 200 }
            Label { text: " Deploying to production..." }
        }
        Hbox {
            Spinner { style: "star"; interval: 100 }
            Label { text: " Running tests..." }
        }

        Item { Tui.flexGrow: 1 }
        Label { text: "Press Ctrl-C to exit" }
    }
}
