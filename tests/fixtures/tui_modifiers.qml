import QtQml 2.15
import Tui 1.0

Screen {
    id: root
    Component.onCompleted: console.log("READY")
    property int step: 0

    onKeyPressed: function(key, text) {
        if (root.step === 0) {
            // Expect Ctrl+A: key=0x01, modifiers has Ctrl
            if (lastModifiers & Mod.Ctrl) {
                console.log("CTRL_OK")
                root.step = 1
            } else {
                console.log("CTRL_FAIL:" + lastModifiers)
                exit(1)
            }
        } else if (root.step === 1) {
            // Expect Alt+x: modifiers has Alt
            if (lastModifiers & Mod.Alt) {
                console.log("ALT_OK")
                exit(0)
            } else {
                console.log("ALT_FAIL:" + lastModifiers)
                exit(1)
            }
        }
    }

    Timer { interval: 5000; running: true; onTriggered: exit(1) }
}
