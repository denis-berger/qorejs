#!/usr/bin/env qorejs
// QML-mode smoke test: verify Qt bindings work in declarative context.
// Showcases: QSysInfo, QFile, QDir, QFileInfo all callable from QML.
import QtQml 2.15

QtObject {
    Component.onCompleted: {
        // QSysInfo — the step-9 binding
        console.log("host:", QSysInfo.machineHostName())
        console.log("kernel:", QSysInfo.kernelVersion())
        console.log("arch:", QSysInfo.currentCpuArchitecture())

        // QFile + QIODevice flags
        var f = new QFile("/proc/version")
        if (f.open(QIODevice.ReadOnly | QIODevice.Text)) {
            console.log("kernel line:", f.readAll().toString().trim())
            f.close()
        }

        // QDir
        var d = new QDir("/tmp")
        console.log("tmp exists:", d.exists(), "entries:", d.count())

        // QFileInfo
        var fi = new QFileInfo("/proc/version")
        console.log("version isFile:", fi.isFile(), "readable:", fi.isReadable())

        exit(0)
    }
}
