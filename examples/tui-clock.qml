#!/usr/bin/env dosjs
// Live clock — updates every second using a QTimer.
// Demonstrates: property bindings, QTimer, Vbox centering.
import QtQml 2.15
import Tui 1.0

Screen {
    id: root
    property string currentDate: Qt.formatDateTime(new Date(), "yyyy-MM-dd")
    property string currentTime: Qt.formatDateTime(new Date(), "hh:mm:ss")

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true
        justifyContent: 1  // YGJustifyCenter
        alignItems: 2      // YGAlignCenter

        Label {
            text: root.currentDate
            fg: 0x888888
        }
        Label {
            text: root.currentTime
            fg: 0x00FF88
        }
        Label {
            text: "Press Ctrl-C to quit"
            fg: 0x444444
        }
    }

    Component.onCompleted: {
        var t = new QTimer();
        t.interval = 1000;
        t.timeout.connect(function() {
            var now = new Date();
            root.currentDate = Qt.formatDateTime(now, "yyyy-MM-dd");
            root.currentTime = Qt.formatDateTime(now, "hh:mm:ss");
        });
        t.start();
    }
}
