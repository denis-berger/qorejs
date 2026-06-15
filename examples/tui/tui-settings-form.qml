import QtQml
import Tui

// Integration demo combining the new widgets into one screen: a RadioSet
// (single choice), a SelectionList (multi-select), and a Tree (hierarchy),
// with a word-wrapped help Label. Tab cycles focus between the three controls;
// the status line updates live as the selection changes.

Screen {
    id: root

    function pluginSummary() {
        // selectedItems is a QStringList (not a JS Array) — index it by length.
        var items = plugins ? plugins.selectedItems : [];
        var s = "";
        for (var i = 0; i < items.length; ++i) s += (i ? "," : "") + items[i];
        return s;
    }

    function summary() {
        return "theme=" + (theme ? theme.currentValue : "") +
               "  plugins=[" + pluginSummary() + "]" +
               "  open=" + (files && files.currentNode ? files.currentNode.label : "-");
    }

    Vbox {
        padding: 1
        spacing: 1

        Label { text: "Settings  (Tab moves between controls)"; fg: 0x00FFFF }

        Hbox {
            spacing: 4

            Vbox {
                spacing: 1
                Label { text: "Theme"; fg: 0x00FF00 }
                RadioSet {
                    id: theme
                    focus: true
                    onChanged: status.text = root.summary()
                    RadioButton { text: "Light" }
                    RadioButton { text: "Dark"; checked: true }
                    RadioButton { text: "Solarized" }
                }
            }

            Vbox {
                spacing: 1
                Label { text: "Plugins"; fg: 0x00FF00 }
                SelectionList {
                    id: plugins
                    focus: true
                    model: ["lint", "format", "git", "spell", "preview"]
                    onSelectionChanged: status.text = root.summary()
                }
            }

            Vbox {
                spacing: 1
                Label { text: "Project"; fg: 0x00FF00 }
                Tree {
                    id: files
                    focus: true
                    onCurrentIndexChanged: status.text = root.summary()
                    onActivated: status.text = "opened " + currentNode.label
                    model: [
                        { label: "src", expanded: true, children: [
                            { label: "main.cpp" },
                            { label: "util.cpp" }
                        ] },
                        { label: "docs", children: [ { label: "README.md" } ] }
                    ]
                }
            }
        }

        Label {
            width: 52
            wrap: true
            fg: 0x888888
            text: "Up/Down move within a control. Space toggles a plugin; " +
                  "Left/Right collapse or expand a folder, Enter opens a file. " +
                  "Tab cycles the three controls. Press Ctrl-C to quit."
        }

        Label { id: status; fg: 0xFFFF00; text: root.summary() }
    }

    onInterrupted: Qt.quit()
    Timer { interval: 30000; running: true; onTriggered: Qt.quit() }
}
