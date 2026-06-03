import QtQml 2.15
import Tui 1.0

Screen {
    id: first
    Component.onCompleted: {
        // Second Screen must fail construction — either by Qt.createQmlObject
        // returning null, or by throwing. Either outcome counts as success.
        var failed = false;
        var c = null;
        try {
            c = Qt.createQmlObject('import Tui 1.0; Screen {}', first);
        } catch (e) {
            failed = true;
        }
        if (!c || failed) {
            console.log("DOUBLE_OK");
            exit(0);
        } else {
            console.log("DOUBLE_BAD");
            exit(2);
        }
    }
}
