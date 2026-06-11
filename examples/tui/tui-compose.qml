#!/usr/bin/env qorejs
// TUI Composition (v0.11, Tier 2 — Model B) — put children INSIDE a widget.
//
//   run:  qorejs examples/tui/tui-compose.qml
//
// Under Model B a widget is a paint + a container: its own chrome is drawn by
// an internal appearance child, and any children YOU place inside it flow
// beside that chrome (a `flexDirection: Row`).  So `Button { Spinner {} }` is a
// button whose label sits next to a live spinner — no new widget type needed.
// The button still behaves like a button (Enter/Space/click → clicked).
//
//   - The first button embeds a Spinner that animates while the app runs.
//   - The second embeds a colored Label badge.
//   - The "Layout knobs" row shows you can place children where you want:
//       * the widget is a normal flex container, so `flexDirection: Tui.Column`
//         stacks children BELOW the chrome instead of beside it;
//       * a child with explicit `x`/`y` is positioned absolutely and overlaps
//         the chrome wherever you put it.
//     (The chrome is always the first flow child; to reorder around it — or to
//     wrap a child inside the brackets — you author the look as a Skin instead.)
//   - Tab / arrows move focus; Enter/Space "clicks" (the counter updates).
//   - Ctrl-C quits.

import QtQml
import Tui

Screen {
    id: root
    mouseMode: Screen.Implicit

    property int clicks: 0

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true
        padding: 1
        spacing: 1

        Label { text: "  Composition: children placed inside a widget flow beside its chrome." }
        Label { text: "  Clicks: " + root.clicks }

        Hbox {
            spacing: 2
            padding: 1

            // A button with a live Spinner child — a "working…" button.
            Button {
                id: workBtn
                text: "Working"
                focus: true
                onClicked: root.clicks++
                Spinner { style: Spinner.Dots; running: true }
            }

            // A button with a colored Label "badge" child.
            Button {
                text: "Inbox"
                focus: true
                onClicked: root.clicks++
                Label { text: " [9]"; fg: 0xffcc00 }
            }
        }

        Label { text: "  The buttons still click (Enter/Space) — composition adds visuals, not new types." }

        Label { text: "  Layout knobs — children go beside, over, or wherever you position them:" }

        Hbox {
            spacing: 2
            padding: 1

            // Default: children flow BESIDE the chrome (flexDirection: Row).
            Button {
                text: "Beside"
                focus: true
                onClicked: root.clicks++
                Label { text: " ←me"; fg: 0x88ccff }
            }

            // Stacked: flexDirection "column" puts the child OVER/under the chrome.
            Button {
                text: "Stacked"
                focus: true
                flexDirection: Tui.Column
                onClicked: root.clicks++
                Label { text: "↑ above"; fg: 0x88ccff }
            }

            // Absolute: an explicit x/y child floats over the chrome, out of flow.
            Button {
                text: "Overlap"
                focus: true
                onClicked: root.clicks++
                Label { text: "!"; x: 2; y: 0; fg: 0xff5555 }   // lands on the chrome
            }
        }

        Label { text: "  Ctrl-C to quit." }
    }
}
