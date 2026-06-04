#!/usr/bin/env qorejs
// System info dashboard — deep nesting of Hbox/Vbox with mixed sizing.
import QtQml 2.15
import Tui 1.0

Screen {
    id: root

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true
        spacing: 1

        // Header bar
        Label {
            text: "  qorejs system dashboard"
            Tui.fillWidth: true
            fg: 0x000000
            bg: 0x00CCCC
        }

        // Two-column layout
        Hbox {
            Tui.fillWidth: true
            Tui.fillHeight: true
            spacing: 2

            // Left column — identity
            Vbox {
                Tui.fillHeight: true
                Tui.preferredWidth: 30
                Label { text: "=== Identity ==="; fg: 0xFFFF00 }
                Label { text: "Host: " + QSysInfo.machineHostName() }
                Label { text: "Kernel: " + QSysInfo.kernelVersion() }
                Label { text: "Arch: " + QSysInfo.currentCpuArchitecture() }
                Label { text: "OS: " + QSysInfo.prettyProductName() }
            }

            // Right column — cpuinfo
            Vbox {
                Tui.fillHeight: true
                Tui.fillWidth: true
                Label { text: "=== /proc/cpuinfo ==="; fg: 0xFFFF00 }
                Label { text: ""; id: cpuModel }
                Label { text: ""; id: cpuCores }

                Component.onCompleted: {
                    var f = new QFile("/proc/cpuinfo");
                    if (f.open(QIODevice.ReadOnly)) {
                        var data = f.readAll().toString();
                        f.close();
                        var modelMatch = data.match(/model name\s*:\s*(.+)/);
                        if (modelMatch) cpuModel.text = modelMatch[1].trim();
                        var cores = (data.match(/processor/g) || []).length;
                        cpuCores.text = "cores: " + cores;
                    }
                }
            }
        }
    }

    Component.onCompleted: {
        setTimeout(function() { exit(0); }, 3000);
    }
}
