import QtQml 2.15
import Tui 1.0

Screen {
    id: root

    Component.onCompleted: {
        console.error("COLS:" + root.columns);
        console.error("ROWS:" + root.rows);
    }

    onResized: {
        console.error("RESIZED:" + root.columns + "x" + root.rows);
        exit(0);
    }

    // Timeout: if no resize arrives within 3 seconds, fail.
    Timer {
        interval: 3000
        running: true
        onTriggered: {
            console.error("TIMEOUT");
            exit(1);
        }
    }
}
