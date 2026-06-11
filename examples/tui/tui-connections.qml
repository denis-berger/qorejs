#!/usr/bin/env qorejs
// Declarative signal handling with QtQml's Connections element.
// Demonstrates: Connections { target, function onSignal() {} }.
import QtQml 2.15
import Tui 1.0

Screen {
    id: root
    property int ticks: 0

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true
        justifyContent: Tui.JustifyCenter
        alignItems: Tui.AlignCenter
        spacing: 1

        Label {
            id: counter
            text: "0"
            fg: 0x00FF88
        }
        Label {
            id: msg
            text: ""
            fg: 0x888888
        }
    }

    Timer {
        id: ticker
        interval: 500
        repeat: true
        running: true
    }

    // Connections: declarative signal handler — no .connect() needed.
    Connections {
        target: ticker
        function onTriggered() {
            root.ticks++;
            counter.text = "" + root.ticks;
            if (root.ticks === 3) msg.text = "halfway";
            if (root.ticks >= 6) {
                msg.text = "done";
                ticker.stop();
                setTimeout(function() { exit(0); }, 500);
            }
        }
    }
}
