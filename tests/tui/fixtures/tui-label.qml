import QtQml 2.15
import Tui 1.0

Screen {
    id: root
    property string greeting: "HELLO"

    Label { text: "STATIC"; x: 0; y: 0; width: 6; height: 1 }
    Label { text: root.greeting; x: 0; y: 1; width: 10; height: 1 }

    Component.onCompleted: {
        root.greeting = "WORLD";
        setTimeout(function() {
            var snap = root.inspect();
            var lines = snap.split("\n");
            if (lines[0] !== "STATIC") {
                console.error("FAIL row0: " + JSON.stringify(lines[0]));
                exit(1);
            }
            if (lines[1] !== "WORLD") {
                console.error("FAIL row1: " + JSON.stringify(lines[1]));
                exit(1);
            }
            console.error("LABEL_OK");
            exit(0);
        }, 50);
    }
}
