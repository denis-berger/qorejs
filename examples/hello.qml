#!/usr/bin/env qorejs
import QtQml

QtObject {
    property string greeting: "hello, qorejs (QML mode)"
    Component.onCompleted: {
        console.log(greeting)
        console.log("os:", Qt.platform.os)
        console.log("argv:", JSON.stringify(argv))
        exit(0)
    }
}
