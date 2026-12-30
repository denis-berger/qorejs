import QtQml
import Tui

Canvas {
    id: previewRoot
    bg: 0x222222

    property var previewObject: null
    property string lastError: ""

    // The preview is a child of this Canvas, so the theme is for it and not for the editor.
    // "" is none: the colours of the terminal.
    property string themeName: ""
    theme: Theme { name: previewRoot.themeName }

    function markStale() {
        if (previewRoot.previewObject)
            previewRoot.previewObject.visible = false;
        previewRoot.clear();
        previewRoot.lastError = "";
        previewRoot.drawText(1, 1, "typing...", 0x888888);
    }

    // Is it complete enough for Qt.createQmlObject()? The type compiler of Qt 6.8 crashes on an
    // expression that ends in "." or ":", where it should report an error.
    function qmlLooksComplete(sourceQml) {
        var depth = 0;
        for (var i = 0; i < sourceQml.length; i++) {
            if (sourceQml[i] === '{') depth++;
            else if (sourceQml[i] === '}') depth--;
        }
        if (depth !== 0) return false;

        var lines = sourceQml.split('\n');
        for (var j = 0; j < lines.length; j++) {
            var trimmed = lines[j].replace(/\s+$/, '');
            if (trimmed.endsWith('.') || trimmed.endsWith(':'))
                return false;
        }
        return true;
    }

    function refresh(sourceQml) {
        previewRoot.clear();

        if (!sourceQml) {
            if (previewRoot.previewObject) {
                previewRoot.previewObject.destroy(1000);
                previewRoot.previewObject = null;
            }
            return;
        }

        if (!qmlLooksComplete(sourceQml)) {
            previewRoot.lastError = "incomplete";
            previewRoot.drawText(1, 1, "incomplete", 0x888888);
            return;
        }

        var obj = null;
        try {
            obj = Qt.createQmlObject(sourceQml, previewRoot);
        } catch (e) {
            previewRoot.lastError = "" + e;
            var lines = previewRoot.lastError.split('\n');
            previewRoot.drawText(1, 1, "QML Error:", 0xFF4444);
            for (var i = 0; i < lines.length && i + 2 < previewRoot.height; i++)
                previewRoot.drawText(1, 2 + i, lines[i], 0xFF8888);
            return;
        }

        previewRoot.lastError = "";

        if (previewRoot.previewObject)
            previewRoot.previewObject.destroy(1000);

        previewRoot.previewObject = obj;

        obj.width = previewRoot.width;
        obj.height = previewRoot.height;
    }
}
