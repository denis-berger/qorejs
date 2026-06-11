import QtQml 2.15
import Tui 1.0

// Claude-Code-style inline prompt: command history scrolls above,
// input + status bar live at the bottom.
InlineRegion {
    id: root
    regionHeight: 4

    property int cmdCount: 0

    function timestamp() {
        var d = new Date();
        var h = d.getHours(); var m = d.getMinutes(); var s = d.getSeconds();
        return (h < 10 ? "0" : "") + h + ":" +
               (m < 10 ? "0" : "") + m + ":" +
               (s < 10 ? "0" : "") + s;
    }

    onInterrupted: {
        root.log("[" + timestamp() + "] interrupted — goodbye.");
    }

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true

        Label {
            id: status
            text: "qorejs shell  |  type a command, 'quit' to exit"
            Tui.fillWidth: true
        }

        Item { Tui.flexGrow: 1 }

        Hbox {
            Tui.fillWidth: true
            Label { text: "> "; Tui.alignSelf: Tui.AlignCenter }
            Input {
                id: inp
                focus: true
                Tui.fillWidth: true
                placeholderText: "command..."
                onAccepted: {
                    var cmd = inp.text;
                    inp.text = "";
                    if (cmd === "") return;
                    if (cmd === "quit" || cmd === "exit") {
                        root.log("[" + root.timestamp() + "] > " + cmd);
                        root.log("goodbye.");
                        Qt.quit();
                    }
                    root.cmdCount++;
                    root.log("[" + root.timestamp() + "] > " + cmd);
                    root.log("  [" + root.cmdCount + "] ok: " + cmd);
                    status.text = "qorejs shell  |  " + root.cmdCount + " commands run";
                }
            }
        }
    }
}
