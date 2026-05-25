import QtQml 2.15
import Tui 1.0

// Button click test: Tab to focus, Enter to click, exits with "CLICKED".

Screen {
    id: root

    Vbox {
        padding: 2

        Button {
            text: "OK"
            focus: true
            onClicked: {
                console.error("CLICKED");
                exit(0);
            }
        }
    }

    Component.onCompleted: console.log("READY")

    onKeyPressed: function(key, text) {
        if (key === 113) exit(1) // 'q' = bailout
    }

    onInterrupted: exit(1)
    Timer { interval: 5000; running: true; onTriggered: exit(1) }
}
