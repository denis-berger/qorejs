#!/usr/bin/env qorejs
// File→category inference (plans/done/010-qml-logging.md §3.2). A bare QML
// console.info lands in Qt's "qml" category; the dispatcher relabels it to the
// emitting file's basename (here "test-log-inference") for display
// organization, observable via Log.history().
//
// Relabel ONLY — the level gate fired pre-handler on "qml", so this is NOT
// per-file level gating. For that, declare a LoggingCategory and pass it.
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
