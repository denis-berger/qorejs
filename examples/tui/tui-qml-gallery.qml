// Showcase of the pure-QML widget set (TuiQml) running on the Tui C++ core.
// Checkbox / Progress / Spinner / List / Table / Stack / Input / TextEdit here
// are 100% QML (src/tui_qml/*.qml), built on the base Tui Item — no per-widget
// C++.  Input/TextEdit drive the real terminal cursor (bar in insert mode).
//
//   qorejs examples/tui/tui-qml-gallery.qml
//
// Tab moves between the focusables (List, Checkbox, Buttons); arrows navigate
// within the List; Space/Enter toggles the Checkbox and clicks Buttons; mouse
// works too (mouseMode: Implicit). Ctrl-C quits.
import QtQml 2.15
import Tui 1.0 as T
import TuiQml 1.0

T.Screen {
    id: root
    mouseMode: T.Screen.Implicit

    Vbox {
        padding: 1
        spacing: 1

        Label { text: "TuiQml gallery — pure-QML widgets on the Tui core"; fg: 0x00FF00 }
        Label { id: status; text: "Tab to navigate · arrows in the list · Space toggles · Ctrl-C quits" }

        Hbox {
            spacing: 3

            // --- left column: a List driving the status line ---
            Vbox {
                spacing: 1
                Label { text: "Fruit (List):"; fg: 0xFFCC00 }
                List {
                    id: fruit
                    focus: true
                    model: ["Apple", "Banana", "Cherry", "Date", "Elderberry"]
                    onCurrentItemChanged: status.text = "Selected: " + currentItem
                    onAccepted: status.text = "Chosen: " + currentItem
                }
            }

            // --- middle column: Checkbox drives Spinner + Progress ---
            Vbox {
                spacing: 1
                Checkbox {
                    id: animate
                    focus: true
                    text: "Animate"
                    checked: true
                    onToggled: status.text = checked ? "Animating" : "Paused"
                }
                Hbox {
                    spacing: 1
                    Spinner { running: animate.checked }
                    Label { text: animate.checked ? "working…" : "idle" }
                }
                Progress { id: bar; value: 0.0; showPercent: true }
            }

            // --- right column: a Table ---
            Vbox {
                spacing: 1
                Label { text: "Inventory (Table):"; fg: 0xFFCC00 }
                Table {
                    columns: [{ header: "Item", width: 10, key: "name" },
                              { header: "Qty", width: 4, key: "qty" }]
                    model: [{ name: "Apples", qty: "12" },
                            { name: "Bananas", qty: "7" },
                            { name: "Cherries", qty: "30" }]
                }
            }
        }

        // --- text entry: Input + multi-line TextEdit (Tab between them) ---
        Hbox {
            spacing: 3
            Vbox {
                spacing: 1
                Label { text: "Name (Input):"; fg: 0xFFCC00 }
                Input {
                    id: name
                    focus: true
                    placeholderText: "type a name…"
                    onAccepted: status.text = "Hello, " + text + "!"
                }
            }
            Vbox {
                spacing: 1
                Label { text: "Notes (TextEdit, Tab inserts spaces):"; fg: 0xFFCC00 }
                TextEdit {
                    id: notes
                    focus: true
                    text: "first line\nsecond line"
                }
            }
        }

        // --- a Stack page switcher ---
        Hbox {
            spacing: 2
            Button {
                text: "Flip page"
                focus: true
                onClicked: pages.currentIndex = (pages.currentIndex + 1) % pages.count
            }
            Stack {
                id: pages
                currentIndex: 0
                Label { text: "Page 0 — the front"; fg: 0x66CCFF }
                Label { text: "Page 1 — the back";  fg: 0xFF99CC }
            }
        }

        Hbox {
            spacing: 2
            Button { text: "Quit"; focus: true; onClicked: Qt.quit() }
            Label { text: "(Ctrl-C also quits)"; fg: 0x888888 }
        }
    }

    // Drive the Progress bar while "Animate" is checked.
    Timer {
        interval: 120; running: true; repeat: true
        onTriggered: if (animate.checked) bar.value = bar.value >= 1.0 ? 0.0 : bar.value + 0.05
    }

    onInterrupted: Qt.quit()
    Timer { interval: 120000; running: true; onTriggered: Qt.quit() }
}
