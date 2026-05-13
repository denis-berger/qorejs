#!/usr/bin/env dosjs
import QtQml 2.15

QtObject {
    property string greeting: "hello, dosjs (QML mode)"
    Component.onCompleted: {
        console.log(greeting)
        console.log("os:", Qt.platform.os)
        console.log("argv:", JSON.stringify(argv))
        exit(0)
    }
}
