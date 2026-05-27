import QtQml 2.15
import Tui 1.0

Screen {
    id: root
    property string filePath: argv.length > 1 ? argv[1] : ""

    property string defaultSource:
        'import QtQml 2.15\n' +
        'import Tui 1.0\n\n' +
        'Item {\n' +
        '    Vbox {\n' +
        '        Tui.fillWidth: true\n' +
        '        Label { text: "Hello from live editor!" }\n' +
        '        Progress { value: 0.6; Tui.fillWidth: true; showPercent: true }\n' +
        '        Hbox {\n' +
        '            Spinner {}\n' +
        '            Label { text: " Loading..." }\n' +
        '        }\n' +
        '    }\n' +
        '}'

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true

        Hbox {
            Tui.fillWidth: true
            Tui.flexGrow: 1

            EditorPane {
                id: editor
                Tui.fillWidth: true
                Tui.fillHeight: true
                onSourceChanged: {
                    preview.markStale()
                    refreshTimer.restart()
                }
            }

            Label {
                text: "│"
                Tui.fillHeight: true
                fg: 0x555555
            }

            PreviewPane {
                id: preview
                Tui.fillWidth: true
                Tui.fillHeight: true
            }
        }

        Label {
            Tui.fillWidth: true
            fg: 0x000000
            bg: 0x00CCCC
            text: {
                var s = " ";
                if (root.filePath) s += root.filePath + " | ";
                s += "Ln " + (editor.cursorRow + 1) +
                     ", Col " + (editor.cursorCol + 1);
                if (preview.lastError)
                    s += " | ERROR";
                return s;
            }
        }
    }

    Timer {
        id: refreshTimer
        interval: 400
        repeat: false
        onTriggered: preview.refresh(editor.source)
    }

    Component.onCompleted: {
        if (root.filePath) {
            var f = new QFile(root.filePath);
            if (f.open(QIODevice.ReadOnly)) {
                editor.source = f.readAll().toString();
                f.close();
            }
        }
        if (!editor.source)
            editor.source = root.defaultSource;

        refreshTimer.start();
    }

    // Ctrl+S = save (raw byte 0x13)
    onKeyPressed: function(key, text) {
        if (key === 0x13 && root.filePath) {
            var f = new QFile(root.filePath);
            if (f.open(QIODevice.WriteOnly)) {
                f.write(editor.source);
                f.close();
            }
        }
    }

    onInterrupted: exit(0)
}
