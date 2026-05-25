import QtQml 2.15
import Tui 1.0

// Button Space key test: Space triggers click.

Screen {
    id: root

    Vbox {
        padding: 2

        Button {
            text: "OK"
            focus: true
            onClicked: {
                console.error("SPACE_CLICKED");
                exit(0);
            }
        }
    }

    Component.onCompleted: console.log("READY")

    onKeyPressed: function(key, text) {
        if (key === 113) exit(1)
    }

    onInterrupted: exit(1)
    Timer { interval: 5000; running: true; onTriggered: exit(1) }
}
