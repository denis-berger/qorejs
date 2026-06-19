#!/usr/bin/env qorejs
// Regression: calling exit() synchronously inside Component.onCompleted
// must terminate the process. Component.onCompleted runs during
// component.create(), i.e. BEFORE app.exec() — so a naive
// QCoreApplication::exit() would be a no-op and the loop would never quit.
// The exit() global must defer until the loop is running.
import QtQml 2.15

QtObject {
    Component.onCompleted: {
        console.log("OK: qml sync exit")
        exit(0)
    }
}
