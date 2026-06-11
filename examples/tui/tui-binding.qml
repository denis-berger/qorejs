#!/usr/bin/env qorejs
// Conditional property override using QtQml's Binding element.
// Binding overrides a property while `when` is true, restores it when false.
// Note: V4 does not reliably handle multiple Bindings on the same property
// with different `when` conditions — use property expressions for multi-state.
import QtQml 2.15
import Tui 1.0

Screen {
    id: root
    property bool alert: false

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true
        justifyContent: Tui.JustifyCenter
        alignItems: Tui.AlignCenter
        spacing: 1

        Label {
            id: statusLabel
            text: "System normal"
            fg: 0x00CC44
        }

        Label {
            id: detailLabel
            text: "All checks passed"
            fg: 0x888888
        }
    }

    // Binding overrides target properties while alert is true.
    Binding { when: root.alert; target: statusLabel; property: "text"; value: "ALERT" }
    Binding { when: root.alert; target: statusLabel; property: "fg";   value: 0xFF4444 }
    Binding { when: root.alert; target: detailLabel; property: "text"; value: "Temperature exceeding threshold" }
    Binding { when: root.alert; target: detailLabel; property: "fg";   value: 0xFF8800 }

    Timer {
        interval: 1000
        repeat: true
        running: true
        property int step: 0
        onTriggered: {
            step++;
            root.alert = (step === 3 || step === 4);
            if (step >= 6) Qt.quit();
        }
    }
}
