import QtQml 2.15
import Tui 1.0

InlineRegion {
    id: root
    regionHeight: 3

    property string result: ""

    Vbox {
        Tui.fillWidth: true
        Hbox {
            Tui.fillWidth: true
            Label { text: "> " }
            Input {
                id: inp
                focus: true
                Tui.fillWidth: true
                onAccepted: {
                    root.result = inp.text;
                    root.log("typed: " + inp.text);
                    inp.text = "";
                }
            }
        }
        Label { id: out; text: "result=" + root.result }
    }

    Component.onCompleted: console.error("READY")

    onKeyPressed: function(key, text) {
        if (key === Key.Escape) {
            if (root.result === "hi") {
                console.error("INLINE_INTERACTIVE_OK");
                exit(0);
            } else {
                console.error("FAIL: expected result='hi', got '" + root.result + "'");
                exit(1);
            }
        }
    }

    Timer { interval: 5000; running: true; onTriggered: { console.error("FAIL: timeout"); exit(1) } }
}
