import QtQml 2.15
import Tui 1.0

Screen {
    id: root
    property string filePath: argv.length > 1 ? argv[1] : ""

    // Built-in palettes the live preview cycles through (Ctrl+T). Index 0 =
    // "default" = no theme. Only the preview is themed — the editor chrome and
    // status bar keep their fixed colors.
    property var previewThemes: ["default", "dark", "light", "nord", "dracula", "gruvbox", "catppuccin"]
    property int previewThemeIndex: 0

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
                themeName: root.previewThemeIndex === 0
                    ? "" : root.previewThemes[root.previewThemeIndex]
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
                s += " | Theme: " + root.previewThemes[root.previewThemeIndex];
                if (preview.lastError)
                    s += " | ERROR";
                s += " | ^S save  ^T theme";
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

    // Ctrl+S = save (0x13), Ctrl+T = cycle preview theme (0x14). Control keys
    // bubble here past the focused editor (they carry no text, so TextEdit
    // ignores them).
    onKeyPressed: function(key, text) {
        if (key === 0x13 && root.filePath) {
            var f = new QFile(root.filePath);
            if (f.open(QIODevice.WriteOnly)) {
                f.write(editor.source);
                f.close();
            }
        } else if (key === 0x14) {
            root.previewThemeIndex =
                (root.previewThemeIndex + 1) % root.previewThemes.length;
        }
    }

    onInterrupted: exit(0)
}
