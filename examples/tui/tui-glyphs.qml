#!/usr/bin/env qorejs
// TUI Glyph layer (v0.11) — the chrome-character sibling of the Theme palette.
//
//   run:  qorejs examples/tui/tui-glyphs.qml
//
// A `Theme` carries glyph roles alongside its colors: borderStyle / buttonStyle
// / toggleStyle / scrollbarStyle / markerStyle each name a preset, and a shared
// `unicode` flag forces the ASCII fallback of every role.  Like colors, glyph
// roles cascade up the item tree and a swap is repaint-only (every preset keeps
// the same column footprint, so layout never moves).
//
//   - b / o / t / s / m  cycle the border / button / toggle / scrollbar / marker preset.
//   - u                  toggles unicode (ASCII fallback across all roles).
//   - Tab / arrows       move focus.   Ctrl-C quits.

import QtQml
import Tui

Screen {
    id: root
    mouseMode: Screen.Implicit

    property var borders:    ["single", "double", "rounded", "thick", "ascii", "none"]
    property var buttons:    ["brackets", "angles", "arrows", "guillemets"]
    property var toggles:    ["brackets", "boxes", "parens"]
    property var scrollbars: ["half-block", "full-block", "pipe"]
    property var markers:    ["chevron", "arrow", "star"]
    property int bi: 1
    property int oi: 1
    property int ti: 2
    property int si: 1
    property int mi: 1
    property bool uni: true

    theme: Theme {
        id: glyphs
        name: "nord"
        borderStyle:    root.borders[root.bi]
        buttonStyle:    root.buttons[root.oi]
        toggleStyle:    root.toggles[root.ti]
        scrollbarStyle: root.scrollbars[root.si]
        markerStyle:    root.markers[root.mi]
        unicode:        root.uni
    }

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true
        padding: 1
        spacing: 1

        Label { text: "  Glyphs — b/o/t/s/m cycle, u toggles unicode (" +
                      (root.uni ? "on" : "off") + ")" }

        Hbox {
            Tui.fillWidth: true
            Tui.fillHeight: true
            spacing: 2

            Vbox {
                Tui.fillWidth: true
                spacing: 1
                border: true
                borderTitle: " border: " + root.borders[root.bi] + " "

                Button { text: "button: " + root.buttons[root.oi]; focus: true }
                Checkbox { text: "toggle: " + root.toggles[root.ti]; checked: true; focus: true }
                List {
                    focus: true
                    Tui.fillWidth: true
                    height: 3
                    model: ["marker: " + root.markers[root.mi], "second", "third"]
                }
            }

            ScrollView {
                Tui.fillWidth: true
                height: 5
                border: true
                borderTitle: " scrollbar: " + root.scrollbars[root.si] + " "
                showScrollBar: true
                focus: true
                Vbox {
                    Repeater {
                        model: 12
                        Label { text: "scroll line " + (index + 1) }
                    }
                }
            }
        }

        Label { text: "  Ctrl-C to quit." }
    }

    onKeyPressed: function(key, text) {
        switch (text) {
        case "b": root.bi = (root.bi + 1) % root.borders.length;    break;
        case "o": root.oi = (root.oi + 1) % root.buttons.length;    break;
        case "t": root.ti = (root.ti + 1) % root.toggles.length;    break;
        case "s": root.si = (root.si + 1) % root.scrollbars.length; break;
        case "m": root.mi = (root.mi + 1) % root.markers.length;    break;
        case "u": root.uni = !root.uni;                             break;
        }
    }
}
