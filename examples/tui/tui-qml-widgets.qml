// The widgets, drawn by the DefaultSkin of TuiQml instead of C++. State and behaviour are the same.
//
//   qorejs examples/tui/tui-qml-widgets.qml
//
// Tab goes from one to the next; the TextEdit takes Tab for itself, Shift-Tab leaves it.
import QtQml
import Tui
import TuiQml as Q

Screen {
    id: root
    skin: Q.DefaultSkin {}
    mouseMode: Screen.Implicit

    Vbox {
        padding: 1
        spacing: 1

        Label { text: "C++ widgets via the TuiQml default skin"; fg: 0x00FF00 }
        Label { id: status; text: "Tab between fields, Enter to accept" }

        // Text with styles goes through the skin as well.
        Label {
            text: "ERROR: styled text renders under the skin"
            spans: [ { start: 0, length: 5, fg: 0xFF5555, attrs: Attr.Bold } ]   // "ERROR"
        }

        Hbox {
            spacing: 2
            Button { text: "OK";     focus: true; onClicked: status.text = "OK clicked" }
            Button { text: "Cancel"; focus: true; onClicked: status.text = "Cancel clicked" }
            Button { text: "Quit";   focus: true; onClicked: Qt.quit() }
        }

        // Enter shows the text above.
        Input {
            id: inp
            focus: true
            placeholderText: "type, then Enter"
            onAccepted: status.text = "input: " + inp.text
        }

        Hbox {
            spacing: 2
            List {
                id: lst
                focus: true
                model: ["alpha", "beta", "gamma", "delta"]
                // The "a" of each row.
                highlightFg: 0xFFD75F
                highlightAttrs: Attr.Bold
                highlightRanges: [ [0, 4], [3], [1, 4], [4] ]
                onAccepted: status.text = "picked: " + lst.currentItem
            }
            Table {
                id: tbl
                focus: true
                columns: [{ header: "Widget", width: 8, key: "w" }, { header: "Skin", width: 4, key: "s" }]
                model: [{ w: "Input", s: "yes" }, { w: "List", s: "yes" }, { w: "Table", s: "yes" }]
                onAccepted: status.text = "row: " + tbl.currentItem.w
            }
        }

        // Last, since it takes Tab and the arrow keys.
        TextEdit {
            id: editor
            focus: true
            text: "TuiQml default skin\nrenders host state\nfor every widget"
            Tui.fillWidth: true
        }

        Label { text: "Ctrl-C to quit"; fg: 0x888888 }
    }

    onInterrupted: Qt.quit()
    Timer { interval: 30000; running: true; onTriggered: Qt.quit() }
}
