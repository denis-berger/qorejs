#!/usr/bin/env qorejs
// QFile from QML mode — same bindings live on the engine, so `new QFile(...)`
// and `QIODevice.ReadOnly` must work identically inside a QML script.
import QtQml 2.15

QtObject {
    function check(cond, msg) {
        if (!cond) { console.error("FAIL:", msg); exit(1); }
    }
    Component.onCompleted: {
        const f = new QFile("/proc/cpuinfo")
        check(f.exists(),                                             "exists")
        check(f.open(QIODevice.ReadOnly | QIODevice.Text),            "open")
        const text = f.readAll().toString()
        check(text.length > 0,                                        "non-empty")
        check(text.indexOf("processor") >= 0,                         "contains processor")
        f.close()
        console.log("OK: qfile qml")
        exit(0)
    }
}
