#!/usr/bin/env qorejs
// QML mode demo: property bindings + QtQml's Timer element.
// `display` recomputes automatically whenever `ticks` changes.
import QtQml 2.15

QtObject {
    id: root
    property int ticks: 0
    property string display: "[" + ticks + "] " +
        Qt.formatDateTime(new Date(), "hh:mm:ss")

    property Timer t: Timer {
        interval: 500
        repeat: true
        running: true
        onTriggered: {
            root.ticks++
            console.log(root.display)
            if (root.ticks >= 5) exit(0)
        }
    }
}
