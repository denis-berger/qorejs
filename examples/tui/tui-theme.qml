#!/usr/bin/env qorejs
// TUI Theming (v0.11, Tier 3) — one palette drives every widget's colors.
//
//   run:  qorejs examples/tui/tui-theme.qml
//
// A `Theme` element is a non-visual palette placed in a Screen subtree.  Every
// item resolves a semantic role (base / accent / focus / selection / header /
// muted / border) by walking up to the nearest `theme:`; widgets read those
// roles at paint time instead of carrying per-instance colors.
//
//   - Tab / arrows move focus (focus role highlights the focused widget).
//   - 1..6 swap the live palette (the whole tree restyles instantly).
//   - The right-hand panel sets its own `theme:` (a scoped override): its
//     widgets stay nord even as the rest of the app changes.
//   - Ctrl-C quits.

import QtQml 2.15
import Tui 1.0

Screen {
    id: root
    mouseMode: Screen.Implicit

    property var palettes: ["dark", "light", "nord", "dracula", "gruvbox", "catppuccin"]
    property int paletteIndex: 2

    // App-wide palette.  Reassigning `name` repaints the whole subtree.
    theme: Theme { id: appTheme; name: root.palettes[root.paletteIndex] }

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true
        padding: 1
        spacing: 1

        Label { text: "  Theme: " + appTheme.name + "   (press 1-6 to swap, Tab to move focus)" }

        Hbox {
            Tui.fillWidth: true
            Tui.fillHeight: true
            spacing: 2

            // ── Left: app-themed widgets ────────────────────────────
            Vbox {
                Tui.fillWidth: true
                spacing: 1
                border: true
                borderTitle: " app palette "

                // `focus: true` opts a widget into the Tab ring (the toolkit's
                // tab-order convention); Tab / Shift-Tab and arrows move between
                // them, and the Focus role highlights the active one.
                Label { text: "A plain label (base role)." }
                Button { text: "Focusable button"; focus: true }
                Checkbox { text: "A checkbox"; checked: true; focus: true }
                Input { placeholderText: "type here (muted placeholder)"; focus: true; Tui.fillWidth: true }
                Progress { value: 0.62; showPercent: true; Tui.fillWidth: true }
                List {
                    focus: true
                    Tui.fillWidth: true
                    height: 3
                    model: ["selection", "role", "drives", "this"]
                }
                Table {
                    focus: true
                    Tui.fillWidth: true
                    height: 3
                    showHeader: true
                    columns: [{ header: "Name", width: 10, key: "n" },
                              { header: "Role", width: 12, key: "r" }]
                    model: [{ n: "header", r: "bold accent" },
                            { n: "rows",   r: "base" }]
                }
            }

            // ── Right: a scoped override (always nord) ──────────────
            Vbox {
                Tui.fillWidth: true
                spacing: 1
                border: true
                borderTitle: " scoped: always nord "
                theme: Theme { name: "nord" }

                Label { text: "This panel sets its own theme." }
                Button { text: "Stays nord"; focus: true }
                Checkbox { text: "Independent of the app palette"; checked: true; focus: true }
                Progress { value: 0.4; Tui.fillWidth: true }
            }
        }

        Label { text: "  Ctrl-C to quit." }
    }

    onKeyPressed: function(key, text) {
        var n = parseInt(text);
        if (!isNaN(n) && n >= 1 && n <= root.palettes.length)
            root.paletteIndex = n - 1;
    }
}
