import QtQml 2.15
import Tui 1.0

Canvas {
    id: previewRoot
    bg: 0x222222

    property var previewObject: null
    property string lastError: ""

    // Theme applied to the previewed content only. The created preview object
    // is a child of this Canvas, so it (and its widgets) resolve theme roles
    // up the tree to here — restyling the live view without touching the
    // editor chrome. Empty name = no theme (terminal default), so the preview
    // renders exactly as before until a palette is picked.
    property string themeName: ""
    theme: Theme { name: previewRoot.themeName }

    function markStale() {
        if (previewRoot.previewObject)
            previewRoot.previewObject.visible = false;
        previewRoot.clear();
        previewRoot.lastError = "";
        previewRoot.drawText(1, 1, "typing...", 0x888888);
    }

    // Returns true if sourceQml looks complete enough to hand to
    // Qt.createQmlObject without crashing the QQmlThread on certain
    // incomplete inputs. Qt 6.8's type compiler segfaults (instead of
    // returning an error) on dangling dots, colons, and other partial
    // property-access expressions.
    function qmlLooksComplete(sourceQml) {
        var depth = 0;
        for (var i = 0; i < sourceQml.length; i++) {
            if (sourceQml[i] === '{') depth++;
            else if (sourceQml[i] === '}') depth--;
        }
        if (depth !== 0) return false;

        // Reject any line that ends with '.' or ':' (trailing property
        // access or binding with no value). The QQmlThread crashes on
        // these instead of producing a parse error.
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
