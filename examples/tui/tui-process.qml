#!/usr/bin/env qorejs
// Declarative Process — run a subprocess and display output in TUI.
// Demonstrates: Process {} with declarative signal handlers.
import QtQml 2.15
import Tui 1.0
import Qore 1.0 // Process {} — qorejs's async Qt bindings

Screen {
    id: root

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true
        justifyContent: Tui.JustifyCenter
        alignItems: Tui.AlignCenter
        spacing: 1

        Label { text: "Process {} example"; fg: 0x00FFFF }
        Label { id: output; text: "waiting..."; fg: 0x888888 }
    }

    Process {
        id: proc
        onStarted: output.text = "running..."
        onReadyReadStandardOutput: {
            output.text = proc.readAllStandardOutput().toString().trim();
        }
        onFinished: {
            output.text = output.text + " (done)";
            setTimeout(function() { exit(0); }, 1000);
        }
    }

    Timer {
        interval: 500
        repeat: false
        running: true
        onTriggered: proc.start("uname", ["-a"])
    }
}
