import QtQml 2.15
import Tui 1.0

Screen {
    id: root

    property int tick: 0

    Hbox {
        Tui.fillWidth: true
        Tui.fillHeight: true

        Vbox {
            Tui.preferredWidth: 30
            Tui.fillHeight: true
            padding: 1

            Label { text: "Canvas demo" }
            Label { text: "Left: imperative drawing" }
            Label { text: "Right: declarative child" }
            Item { Tui.flexGrow: 1 }
            Label { text: "Tick: " + root.tick }
        }

        Canvas {
            id: cv
            Tui.flexGrow: 1
            Tui.fillHeight: true

            Label {
                text: "I'm a child label"
                x: 2; y: 1
            }
        }
    }

    Timer {
        interval: 200; running: true; repeat: true
        onTriggered: {
            root.tick++;
            var w = cv.width;
            var h = cv.height;
            if (w <= 0 || h <= 0) return;

            // Draw a moving dot.
            var col = root.tick % (w - 4) + 2;
            var row = h - 2;
            cv.drawText(col - 1, row, "   ");
            cv.drawText(col, row, "*");
            cv.drawText(2, h - 1, "pos=" + col + "  ");

            if (root.tick > 50) Qt.quit();
        }
    }
}
