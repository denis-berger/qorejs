import QtQml 2.15
import Tui 1.0

// Binding: overrides target property when `when` is true, restores when false.
Screen {
    id: root
    property bool active: false

    Label {
        id: lbl
        text: "off"
        fg: 0x888888
        Tui.fillWidth: true
        Tui.fillHeight: true
    }

    Binding {
        when: root.active
        target: lbl
        property: "text"
        value: "on"
    }

    Timer {
        interval: 100
        repeat: true
        running: true
        property int step: 0
        onTriggered: {
            step++;
            if (step === 2) {
                root.active = true;
            } else if (step === 4) {
                function check(cond, msg) {
                    if (!cond) {
                        console.error("FAIL: " + msg);
                        exit(1);
                    }
                }
                // Binding should be active: text overridden to "on"
                check(lbl.text === "on", "binding active: text=" + lbl.text);

                root.active = false;
            } else if (step === 6) {
                // Binding should be restored: text back to "off"
                if (lbl.text !== "off") {
                    console.error("FAIL: binding not restored, text=" + lbl.text);
                    exit(1);
                }
                console.error("BINDING_OK");
                exit(0);
            }
        }
    }
}
