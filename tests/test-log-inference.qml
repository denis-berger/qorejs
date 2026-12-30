#!/usr/bin/env qorejs
// console.info() of a document has the category "qml" in Qt; the log has the name of the file, here
// "test-log-inference". The level is still that of "qml": it was decided before
// (plans/done/010-qml-logging.md §3.2).
import QtQml
import Log

QtObject {
    Component.onCompleted: {
        // Force the Log singleton (→ handler install) in any host; under qorejs
        // the handler is already eagerly installed, but this keeps the test
        // host-agnostic.
        Log.get("__warmup")

        console.info("probe")          // bare → category "qml", file = this .qml

        const h = Log.history()
        let cat = "?"
        for (let i = 0; i < h.length; ++i) {
            if (h[i].msg === "probe") { cat = h[i].category; break }
        }

        if (cat === "test-log-inference") {
            print("ok: log-inference " + cat)
            Qt.exit(0)
        } else {
            print("FAIL: log-inference inferred [" + cat + "]")
            Qt.exit(1)
        }
    }
}
