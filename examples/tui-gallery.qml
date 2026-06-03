#!/usr/bin/env dosjs
// TUI Gallery — every widget, layout, and feature in one file.
//
//   run:  dosjs examples/tui-gallery.qml
//
// Seven tabs, switched via the button bar at the top.  Mouse and keyboard
// are both active everywhere.  Ctrl-C to quit.

import QtQml 2.15
import Tui 1.0

Screen {
    id: root
    mouseEnabled: true

    // ── shared state ──────────────────────────────────────────────
    property string mouseInfo: ""

    // ── root layout ───────────────────────────────────────────────
    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true

        // Title bar
        Label {
            text: "  dosjs TUI Gallery"
            Tui.fillWidth: true
            fg: 0x000000
            bg: 0x00CCCC
        }

        // Tab bar
        Hbox {
            id: tabBar
            spacing: 1
            Tui.fillWidth: true
            padding: 1

            Button { text: "Labels";    focus: true; mouseEnabled: true; onClicked: stack.currentIndex = 0 }
            Button { text: "Inputs";    focus: true; mouseEnabled: true; onClicked: stack.currentIndex = 1 }
            Button { text: "Btn/Chk";   focus: true; mouseEnabled: true; onClicked: stack.currentIndex = 2 }
            Button { text: "List/Tbl";  focus: true; mouseEnabled: true; onClicked: stack.currentIndex = 3 }
            Button { text: "Prog/Spin"; focus: true; mouseEnabled: true; onClicked: stack.currentIndex = 4 }
            Button { text: "Layout";    focus: true; mouseEnabled: true; onClicked: stack.currentIndex = 5 }
            Button { text: "Scroll/Cv"; focus: true; mouseEnabled: true; onClicked: stack.currentIndex = 6 }

            Label {
                Tui.flexGrow: 1
                fg: 0x888888
                text: "  tab " + stack.currentIndex + "/6"
            }
        }

        // Content area
        Stack {
            id: stack
            currentIndex: 0
            Tui.fillWidth: true
            Tui.flexGrow: 1

            // ════════════════════════════════════════════════════════
            // Tab 0 — Labels
            // ════════════════════════════════════════════════════════
            Vbox {
                Tui.fillWidth: true
                Tui.fillHeight: true
                padding: 1

                Label { text: "── Label ──"; fg: 0x00CC00 }
                Label { text: "" }
                Label { text: "Default (no fg/bg)" }
                Label { text: "fg: 0xFF0000  (red)";           fg: 0xFF0000 }
                Label { text: "fg: 0x00FF00  (green)";         fg: 0x00FF00 }
                Label { text: "fg: 0x0088FF  (blue)";          fg: 0x0088FF }
                Label { text: "fg: 0xFFFF00  (yellow)";        fg: 0xFFFF00 }
                Label { text: "fg: 0xFF00FF  (magenta)";       fg: 0xFF00FF }
                Label { text: "fg: 0x00CCCC  (cyan)";          fg: 0x00CCCC }
                Label { text: "" }
                Label { text: " bg: 0x444444, no fg";          bg: 0x444444 }
                Label { text: " fg+bg";                        fg: 0x000000; bg: 0xFFFF00 }
                Label { text: "" }
                Label { text: "Labels auto-size to their text width." ; fg: 0x888888 }
                Label { text: "Tui.fillWidth stretches them to the parent." ; fg: 0x888888 }

                Label { text: ""; Tui.flexGrow: 1 }
                Label { text: "↑↓ Tab to other sections | Ctrl-C quit"; fg: 0x666666 }
            }

            // ════════════════════════════════════════════════════════
            // Tab 1 — Inputs & TextEdit
            // ════════════════════════════════════════════════════════
            Vbox {
                Tui.fillWidth: true
                Tui.fillHeight: true
                padding: 1
                mouseEnabled: true

                Label { text: "── Input ──"; fg: 0x00CC00 }

                Hbox {
                    spacing: 1
                    Label { text: "Name:" }
                    Input {
                        id: nameInput
                        placeholderText: "type your name..."
                        Tui.fillWidth: true
                        focus: true
                        mouseEnabled: true
                        onAccepted: inputStatus.text = "Hello, " + nameInput.text + "!"
                    }
                }

                Hbox {
                    spacing: 1
                    Label { text: "Code:" }
                    Input {
                        id: codeInput
                        placeholderText: "max 6 chars"
                        maximumLength: 6
                        Tui.fillWidth: true
                        focus: true
                        mouseEnabled: true
                        onAccepted: inputStatus.text = "Code: " + codeInput.text
                    }
                }

                Label {
                    id: inputStatus
                    text: "Press Enter to submit | Insert toggles INS/OVR (mode: " +
                          (nameInput.overwriteMode ? "OVR" : "INS") + ")"
                    fg: 0xCCCC00
                }
                Label {
                    fg: 0x666666
                    text: "Real terminal cursor: blinking bar (insert) / block (overwrite)" +
                          (root.hardwareCursor ? "" : "  [hardwareCursor off → painted cell]")
                }
                Label { text: "" }

                Label { text: "── TextEdit ──"; fg: 0x00CC00 }

                TextEdit {
                    id: textEdit
                    Tui.fillWidth: true
                    Tui.flexGrow: 1
                    focus: true
                    mouseEnabled: true
                    fg: 0xDDDDDD
                    bg: 0x1E1E1E
                    text: "Line 1: editable text\nLine 2: Tab inserts 4 spaces\nLine 3: use arrow keys"
                }

                Label {
                    fg: 0x888888
                    text: "row=" + textEdit.cursorRow + " col=" + textEdit.cursorCol +
                          " lines=" + textEdit.lineCount +
                          "  mode=" + (textEdit.overwriteMode ? "OVR" : "INS")
                }

                Label { fg: 0x666666; text: "Insert toggles INS/OVR (bar vs block, native blink) | Shift+Tab escapes" }
            }

            // ════════════════════════════════════════════════════════
            // Tab 2 — Buttons & Checkboxes
            // ════════════════════════════════════════════════════════
            Vbox {
                Tui.fillWidth: true
                Tui.fillHeight: true
                padding: 1

                Label { text: "── Button ──"; fg: 0x00CC00 }
                Label { text: "" }

                Hbox {
                    spacing: 1
                    Button { text: "Alpha";   focus: true; mouseEnabled: true; onClicked: bcStatus.text = "Alpha clicked" }
                    Button { text: "Bravo";   focus: true; mouseEnabled: true; onClicked: bcStatus.text = "Bravo clicked" }
                    Button { text: "Charlie"; focus: true; mouseEnabled: true; onClicked: bcStatus.text = "Charlie clicked" }
                    Button {
                        text: "Styled"; focus: true; mouseEnabled: true; fg: 0x000000; bg: 0xFF8800
                        onClicked: bcStatus.text = "Styled button (fg+bg)"
                    }
                }

                Label { id: bcStatus; text: "Click a button or press Enter/Space"; fg: 0xCCCC00 }
                Label { text: "" }

                Label { text: "── Checkbox ──"; fg: 0x00CC00 }
                Label { text: "" }

                Checkbox { id: cbA; text: "Enable logging";    focus: true; mouseEnabled: true; onToggled: updateCheckState() }
                Checkbox { id: cbB; text: "Dark mode";         focus: true; mouseEnabled: true; onToggled: updateCheckState() }
                Checkbox { id: cbC; text: "Auto-update";       focus: true; mouseEnabled: true; onToggled: updateCheckState() }
                Checkbox { id: cbD; text: "Show hidden files";  focus: true; mouseEnabled: true; onToggled: updateCheckState() }

                Label { text: "" }

                Label {
                    id: checkState
                    Tui.fillWidth: true
                    fg: 0xCCCCCC
                    text: "(none checked)"
                }

                Label { text: ""; Tui.flexGrow: 1 }
                Label { text: "Space/Enter toggles checkboxes"; fg: 0x888888 }
            }

            // ════════════════════════════════════════════════════════
            // Tab 3 — List & Table
            // ════════════════════════════════════════════════════════
            Vbox {
                Tui.fillWidth: true
                Tui.fillHeight: true
                padding: 1

                Label { text: "── List ──"; fg: 0x00CC00 }

                List {
                    id: galleryList
                    Tui.fillWidth: true
                    Tui.preferredHeight: 8
                    focus: true
                    mouseEnabled: true
                    prefix: "▸ "
                    selectedFg: 0x000000
                    selectedBg: 0x00CCCC
                    model: [
                        "Alabaster", "Beryl", "Cinnabar", "Dioxazine",
                        "Emerald", "Fuchsia", "Glaucous", "Heliotrope",
                        "Indigo", "Jade", "Kobicha", "Lavender"
                    ]
                    onAccepted: ltStatus.text = "Selected: " + galleryList.currentItem
                }

                Label { text: "" }
                Label { text: "── Table ──"; fg: 0x00CC00 }

                Table {
                    id: galleryTable
                    Tui.fillWidth: true
                    Tui.flexGrow: 1
                    focus: true
                    mouseEnabled: true
                    headerFg: 0x000000
                    headerBg: 0x666666
                    selectedFg: 0x000000
                    selectedBg: 0x00CCCC
                    columns: [
                        { header: "Name",  width: 12, key: "name" },
                        { header: "Type",  width: 10, key: "type" },
                        { header: "Color", width: 10, key: "color" }
                    ]
                    model: [
                        { name: "Alabaster",  type: "Mineral",  color: "White" },
                        { name: "Beryl",      type: "Mineral",  color: "Green" },
                        { name: "Cinnabar",   type: "Mineral",  color: "Red" },
                        { name: "Emerald",    type: "Gem",      color: "Green" },
                        { name: "Fuchsia",    type: "Color",    color: "Purple" },
                        { name: "Indigo",     type: "Dye",      color: "Blue" }
                    ]
                    onAccepted: ltStatus.text = "Row: " + galleryTable.currentItem.name +
                                               " (" + galleryTable.currentItem.type + ")"
                }

                Label {
                    id: ltStatus
                    Tui.fillWidth: true
                    fg: 0xCCCC00
                    text: "Up/Down to navigate, Enter to select"
                }
            }

            // ════════════════════════════════════════════════════════
            // Tab 4 — Progress & Spinner
            // ════════════════════════════════════════════════════════
            Vbox {
                id: psTab
                Tui.fillWidth: true
                Tui.fillHeight: true
                padding: 1

                Label { text: "── Progress ──"; fg: 0x00CC00 }
                Label { text: "" }

                Label { text: "0%" }
                Progress { id: p0; Tui.fillWidth: true; value: 0.0 }
                Label { text: "33%" }
                Progress { Tui.fillWidth: true; value: 0.33; showPercent: true }
                Label { text: "66% (orange)" }
                Progress { Tui.fillWidth: true; value: 0.66; showPercent: true; fg: 0xFF8800 }
                Label { text: "100% (custom chars)" }
                Progress { Tui.fillWidth: true; value: 1.0; filledChar: "#"; emptyChar: "-"; showPercent: true; fg: 0x00FF00 }
                Label { text: "animated (auto-fill)" }
                Progress { id: pAnim; Tui.fillWidth: true; showPercent: true; fg: 0x00CCFF }

                Label { text: "" }
                Label { text: "── Spinner ──"; fg: 0x00CC00 }
                Label { text: "" }

                Hbox { spacing: 2
                    Hbox { spacing: 1
                        Spinner { style: "dots"; running: true }
                        Label { text: "dots" }
                    }
                    Hbox { spacing: 1
                        Spinner { style: "line"; interval: 120; running: true }
                        Label { text: "line" }
                    }
                    Hbox { spacing: 1
                        Spinner { style: "box"; interval: 200; running: true }
                        Label { text: "box" }
                    }
                    Hbox { spacing: 1
                        Spinner { style: "star"; interval: 100; running: true }
                        Label { text: "star" }
                    }
                }

                Label { text: ""; Tui.flexGrow: 1 }

                Timer {
                    interval: 80; running: true; repeat: true
                    onTriggered: {
                        if (pAnim.value >= 1.0) pAnim.value = 0.0;
                        else pAnim.value = Math.min(1.0, pAnim.value + 0.01);
                    }
                }
            }

            // ════════════════════════════════════════════════════════
            // Tab 5 — Layouts, Borders & Attached Properties
            // ════════════════════════════════════════════════════════
            Vbox {
                Tui.fillWidth: true
                Tui.fillHeight: true

                // Nested borders
                Vbox {
                    Tui.fillWidth: true
                    Tui.flexGrow: 1
                    border: true
                    borderTitle: "Borders"
                    padding: 1

                    Hbox {
                        Tui.fillWidth: true
                        Tui.flexGrow: 1
                        spacing: 1

                        // Border with custom color
                        Vbox {
                            Tui.flexGrow: 1
                            Tui.fillHeight: true
                            border: true
                            borderTitle: "fg border"
                            borderFg: 0x00CC00
                            padding: 1

                            Label { text: "borderFg:"; fg: 0x00CC00 }
                            Label { text: "0x00CC00" }
                        }

                        // Grid layout
                        Vbox {
                            Tui.flexGrow: 1
                            Tui.fillHeight: true
                            border: true
                            borderTitle: "Grid 3×2"
                            padding: 1

                            Grid {
                                columns: 3
                                spacing: 1
                                Tui.fillWidth: true

                                Label { text: "A1" }
                                Label { text: "B1" }
                                Label { text: "C1" }
                                Label { text: "A2"; fg: 0xFF8800 }
                                Label { text: "B2"; fg: 0xFF8800 }
                                Label { text: "C2"; fg: 0xFF8800 }
                            }
                        }

                        // Attached properties demo
                        Vbox {
                            Tui.flexGrow: 1
                            Tui.fillHeight: true
                            border: true
                            borderTitle: "Attached"
                            borderFg: 0xFF00FF
                            padding: 1

                            Label { text: "Tui.fillWidth"; fg: 0xFF00FF }
                            Label { text: "Tui.fillHeight" }
                            Label { text: "Tui.flexGrow" }
                            Label { text: "Tui.alignSelf" }
                            Label { text: "Tui.margins" }
                            Label { text: "Tui.preferred*" }
                            Label { text: "Tui.minimum*" }
                        }
                    }
                }

                // Hbox with spacing + padding + margins demo
                Hbox {
                    Tui.fillWidth: true
                    spacing: 1
                    padding: 1
                    border: true
                    borderTitle: "Hbox (spacing:1, padding:1)"

                    Label {
                        text: "margin:1"
                        Tui.margins: 1
                        bg: 0x333366
                    }
                    Label {
                        text: "preferredWidth:20"
                        Tui.preferredWidth: 20
                        bg: 0x336633
                    }
                    Label {
                        text: "minW:8"
                        Tui.minimumWidth: 8
                        bg: 0x663333
                    }
                    Label {
                        text: "centered"
                        Tui.alignSelf: "center"
                        fg: 0xFFFF00
                    }
                }
            }

            // ════════════════════════════════════════════════════════
            // Tab 6 — ScrollView & Canvas
            // ════════════════════════════════════════════════════════
            Vbox {
                Tui.fillWidth: true
                Tui.fillHeight: true
                padding: 1

                Label { text: "── ScrollView ──"; fg: 0x00CC00 }

                ScrollView {
                    id: sv
                    Tui.fillWidth: true
                    Tui.preferredHeight: 8
                    contentHeight: 30
                    focus: true
                    mouseEnabled: true

                    Vbox {
                        Repeater {
                            model: 30
                            delegate: Label {
                                text: (index < 10 ? " " : "") + index + ": " +
                                      (index % 7 === 0 ? "ERROR timeout" :
                                       index % 5 === 0 ? "WARN  retry" :
                                       "INFO  event #" + (index * 13 + 7))
                                Tui.fillWidth: true
                                fg: index % 7 === 0 ? 0xFF4444 : index % 5 === 0 ? 0xFFAA00 : -1
                            }
                        }
                    }
                }

                Label {
                    fg: 0x888888
                    text: "Scroll: line " + (sv.scrollY + 1) + "/30  (Up/Down/PgUp/PgDn)"
                }

                Label { text: "" }
                Label { text: "── Canvas ──"; fg: 0x00CC00 }

                Canvas {
                    id: cv
                    Tui.fillWidth: true
                    Tui.flexGrow: 1

                    Label {
                        text: "declarative child"
                        x: 2; y: 1
                        fg: 0x00CCCC
                    }
                }

                Timer {
                    interval: 150; running: true; repeat: true
                    onTriggered: {
                        var w = cv.width;
                        var h = cv.height;
                        if (w <= 4 || h <= 2) return;
                        galleryTick++;
                        cv.clear();
                        cv.drawText(2, 0, "imperative drawText — tick " + galleryTick, 0x00FF00);
                        var col = galleryTick % (w - 6) + 3;
                        cv.drawCell(col, 2, 0x2588 /* █ */, 0xFF8800, -1);  // orange block
                        cv.drawCell(col - 1, 2, 0x2591 /* ░ */, 0x444444, -1);
                        cv.drawText(2, h - 1, "drawCell + drawText", 0x888888);
                        if (galleryTick > 200) galleryTick = 0;
                    }
                }
            }
        }

        // ── Footer ────────────────────────────────────────────────
        Label {
            id: footer
            Tui.fillWidth: true
            fg: 0x000000
            bg: 0x444444
            text: "  Tab: cycle focus | Enter/Space: activate | Click: interact | Ctrl-C quit" +
                  (root.mouseInfo.length > 0 ? "  |  " + root.mouseInfo : "")
        }
    }

    // ── Global mouse tracking ─────────────────────────────────────
    onPressed: function(ev) {
        root.mouseInfo = "mouse btn=" + ev.button + " (" + ev.x + "," + ev.y + ")";
    }
    onWheel: function(ev) {
        root.mouseInfo = "wheel Δ=" + ev.wheelDelta + " (" + ev.x + "," + ev.y + ")";
    }

    // ── Keyboard tab switching — handled per-button via onClicked ─

    // ── Helpers ───────────────────────────────────────────────────
    property int galleryTick: 0

    function updateCheckState() {
        var parts = [];
        if (cbA.checked) parts.push("logging");
        if (cbB.checked) parts.push("dark");
        if (cbC.checked) parts.push("autoupdate");
        if (cbD.checked) parts.push("hidden");
        checkState.text = parts.length > 0 ? ("Active: " + parts.join(", ")) : "(none checked)";
    }

    // ── Exit ──────────────────────────────────────────────────────
    onInterrupted: exit(0)
    Timer { interval: 120000; running: true; onTriggered: exit(0) }
}
