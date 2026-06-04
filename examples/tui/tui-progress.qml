#!/usr/bin/env qorejs
// Animated progress bar — simulates a task progressing 0 → 100%.
// Demonstrates: Timer, property bindings, colored Labels, Hbox/Vbox layout.
import QtQml 2.15
import Tui 1.0

Screen {
    id: root
    property int step: 0   // 0–20 increments

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true
        justifyContent: 1  // YGJustifyCenter
        alignItems: 2      // YGAlignCenter

        Label {
            text: "Building qorejs..."
            fg: 0x00FFFF
        }

        // Progress bar: "[" + filled + empty + "]"
        Hbox {
            Tui.preferredWidth: 22

            Label { text: "["; fg: 0xFFFFFF }
            Label {
                id: barFilled
                text: ""
                fg: 0x000000
                bg: 0x00CC44
            }
            Label {
                id: barEmpty
                text: "                    "  // 20 spaces initial
                fg: 0x444444
                bg: 0x222222
            }
            Label { text: "]"; fg: 0xFFFFFF }
        }

        Label {
            id: pctLabel
            text: "  0%"
            fg: 0x888888
        }
    }

    Timer {
        id: progressTimer
        interval: 80
        repeat: true
        running: true
        onTriggered: {
            root.step++;
            var filled = "";
            var empty  = "";
            for (var i = 0; i < 20; ++i) {
                if (i < root.step) filled += "=";
                else               empty  += " ";
            }
            barFilled.text = filled;
            barEmpty.text  = empty;
            pctLabel.text  = "  " + (root.step * 5) + "%";

            if (root.step >= 20) {
                progressTimer.stop();
                pctLabel.text = "  done!";
                quitTimer.start();   // one-shot; portable quit (works on any host)
            }
        }
    }

    Timer { id: quitTimer; interval: 800; repeat: false; onTriggered: Qt.quit() }
}
