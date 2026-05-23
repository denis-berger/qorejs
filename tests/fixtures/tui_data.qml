import QtQml 2.15
import Tui 1.0

// Verify that the `data` default property routes TuiItem children into the
// visual tree and non-TuiItem objects into resources.
Screen {
    id: root

    // Visual children — explicit positions so they don't overlap
    Label { id: l1; text: "A"; x: 0; y: 0; width: 1; height: 1 }
    Label { id: l2; text: "B"; x: 1; y: 0; width: 1; height: 1 }

    // Non-visual resources
    Timer { id: t1; interval: 9999 }
    QtObject { id: o1 }

    Component.onCompleted: {
        function check(cond, msg) {
            if (!cond) {
                console.error("FAIL: " + msg);
                exit(1);
            }
        }

        // Screen should have 2 visual children (Labels)
        var nc = root.children.length;
        check(nc === 2, "children.length=" + nc + " expected 2");

        // Resources should have 2 non-visual objects (Timer + QtObject)
        var nr = root.resources.length;
        check(nr === 2, "resources.length=" + nr + " expected 2");

        // Verify Labels rendered side-by-side
        var snap = root.inspect();
        var row0 = snap.split("\n")[0];
        check(row0.indexOf("A") !== -1, "Label A visible in row0");
        check(row0.indexOf("B") !== -1, "Label B visible in row0");

        console.error("DATA_OK");
        exit(0);
    }
}
