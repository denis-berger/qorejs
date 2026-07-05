// Proves a QML document can `import "file.js"` (native QML JS-resource import)
// under qorejs — relative resolution works because .qml is loaded from a file://
// URL. Mirrors tests/test-importmodule-from-qml.qml.
import QtQml
import "../examples/lib/qml-helpers.js" as H

QtObject {
    Component.onCompleted: {
        if (H.greeting("t") !== "hello, t (from qml-helpers.js)") {
            console.error("FAIL: greeting=" + H.greeting("t"));
            exit(1);
        }
        if (H.formatBytes(1024) !== "1.0 KiB") {
            console.error("FAIL: formatBytes=" + H.formatBytes(1024));
            exit(1);
        }
        if (H.formatBytes(512) !== "512 B") {
            console.error("FAIL: formatBytes(512)=" + H.formatBytes(512));
            exit(1);
        }
        console.log("qml import js: OK");
        exit(0);
    }
}
