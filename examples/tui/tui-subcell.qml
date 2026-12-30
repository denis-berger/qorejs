#!/usr/bin/env qorejs
// A Progress moves by an eighth of a cell, the thumb of a ScrollView by a half, on a terminal with
// Unicode. The lower bar has `unicode: false`, and jumps.
import QtQml
import Tui

Screen {
    id: root
    property real v: 0.0

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true
        padding: 1
        spacing: 1

        Label { text: "Sub-cell precision  (" + Math.round(root.v * 100) + "%)"; fg: 0x00FFFF }

        Label { text: "smooth — eighth blocks:"; fg: 0x888888 }
        Progress { value: root.v; Tui.fillWidth: true }

        Label { text: "chunky — whole-cell fallback:"; fg: 0x888888 }
        Item {
            theme: Theme { inherit: false; unicode: false }
            Tui.fillWidth: true; Tui.preferredHeight: 1
            Progress { value: root.v; Tui.fillWidth: true; Tui.fillHeight: true }
        }

        Label { text: "scroll thumb glides at half-cell steps:"; fg: 0x888888 }
        ScrollView {
            id: sv
            Tui.fillWidth: true; Tui.preferredHeight: 6; showScrollBar: true
            Vbox {
                Repeater {
                    model: 24
                    Label { text: "line " + (index + 1) }
                }
            }
        }
    }

    // Slowly, so that it can be seen.
    Timer {
        interval: 50; running: true; repeat: true
        onTriggered: {
            root.v += 0.001;
            sv.scrollY = Math.round(root.v * (24 - 6));
            if (root.v >= 1.0) { running = false; quitTimer.start(); }
        }
    }
    Timer { id: quitTimer; interval: 700; repeat: false; onTriggered: Qt.quit() }
}
