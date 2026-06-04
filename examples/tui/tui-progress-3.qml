import QtQml 2.15
import Tui 1.0

// cargo-style inline progress: log lines scroll above, live bars below.
// Multiple crates build in parallel at different speeds.
InlineRegion {
    id: root
    regionHeight: 6

    property var tasks: ["libcore", "libnet", "libcrypto", "qorejs"]
    property var progress: [0, 0, 0, 0]
    property var speeds: [0.04, 0.025, 0.015, 0.008]
    property int done: 0

    onInterrupted: {
        root.log("  Build interrupted.");
    }

    Vbox {
        padding: 1

        Label {
            text: "  Building " + (root.tasks.length - root.done) + " crate(s)..."
            Tui.fillWidth: true
        }

        Repeater {
            model: root.tasks.length
            delegate: Hbox {
                Tui.fillWidth: true
                Label {
                    text: root.tasks[index] + " "
                    width: 12
                }
                Progress {
                    value: root.progress[index]
                    Tui.fillWidth: true
                    showPercent: true
                }
            }
        }
    }

    Timer {
        interval: 60; running: true; repeat: true
        onTriggered: {
            var p = root.progress.slice();
            var anyAdvanced = false;
            for (var i = 0; i < p.length; i++) {
                if (p[i] >= 1.0) continue;
                // Each crate advances at its own speed with some jitter.
                var step = root.speeds[i] * (0.5 + Math.random());
                p[i] = Math.min(1.0, p[i] + step);
                anyAdvanced = true;
                if (p[i] >= 1.0) {
                    root.done++;
                    root.log("  Compiled " + root.tasks[i] + " (ok)");
                }
            }
            root.progress = p;
            if (root.done >= root.tasks.length) {
                running = false;
                root.log("  Build complete: " + root.tasks.length + " crates.");
                Qt.quit();
            }
        }
    }
}
