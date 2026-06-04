#!/usr/bin/env qorejs
// Column-aligned rows — like 'ls -la' output.
// Uses Hbox with preferredWidth Labels for fixed-width columns,
// nested in Vbox for vertical stacking. Shows layout + file I/O.
import QtQml 2.15
import Tui 1.0

Screen {
    id: root

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true
        spacing: 0

        // Header
        Hbox {
            Tui.fillWidth: true
            Label { text: "PERM    "; Tui.preferredWidth: 10; fg: 0x00FFFF }
            Label { text: "SIZE "; Tui.preferredWidth: 8; fg: 0x00FFFF }
            Label { text: "NAME"; Tui.fillWidth: true; fg: 0x00FFFF }
        }

        // Row 1
        Hbox {
            Tui.fillWidth: true
            Label { text: "drwxr-xr-x"; Tui.preferredWidth: 10 }
            Label { text: "4096  "; Tui.preferredWidth: 8 }
            Label { text: "src/"; Tui.fillWidth: true }
        }

        // Row 2
        Hbox {
            Tui.fillWidth: true
            Label { text: "-rw-r--r--"; Tui.preferredWidth: 10 }
            Label { text: "12345 "; Tui.preferredWidth: 8 }
            Label { text: "CMakeLists.txt"; Tui.fillWidth: true }
        }

        // Row 3
        Hbox {
            Tui.fillWidth: true
            Label { text: "-rwxr-xr-x"; Tui.preferredWidth: 10 }
            Label { text: "987   "; Tui.preferredWidth: 8 }
            Label { text: "build/qorejs"; Tui.fillWidth: true }
        }

        // Row 4 — read real data
        Hbox {
            Tui.fillWidth: true
            Label { text: "-rw-r--r--"; Tui.preferredWidth: 10 }
            Label { text: "      "; Tui.preferredWidth: 8; id: fsize }
            Label { text: ""; Tui.fillWidth: true; id: fname }
            Component.onCompleted: {
                var fi = new QFileInfo("CLAUDE.md");
                fname.text = fi.fileName();
                fsize.text = fi.size() + "  ";
            }
        }
    }

    Component.onCompleted: {
        setTimeout(function() { exit(0); }, 3000);
    }
}
