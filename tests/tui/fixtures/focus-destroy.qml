import QtQml
import Tui

// The screen holds RAW m_focusedItem / m_mouseGrabber pointers, so destroying
// a focused item (exactly what a modal does on teardown) used to leave the next
// key dispatch dereferencing freed memory. Create a focused Input dynamically,
// destroy it, then drive keys — a clean exit is the assertion.
Screen {
    id: root

    property var live: null

    Label { text: "focus-destroy" }

    Timer { interval: 50; running: true; onTriggered: {
        var comp = Qt.createComponent("focus-destroy-child.qml")
        if (comp.status === Component.Error) {
            console.error("FOCUS_DESTROY_FAIL " + comp.errorString())
            Qt.quit(); return
        }
        root.live = comp.createObject(root, {})
        root.adopt(root.live)
        root.grantInitialFocus()
        root.ttySendInput("xy")
        if (String(root.live.text) !== "xy") {
            console.error("FOCUS_DESTROY_FAIL child never focused, text='"
                          + root.live.text + "'")
            Qt.quit(); return
        }
        root.live.destroy()
        root.live = null
        step2.start()
    } }

    // destroy() is deferred one loop turn; the keys below land after the item
    // is gone, on a screen that must no longer be pointing at it.
    Timer { id: step2; interval: 50; onTriggered: {
        root.ttySendInput("zz")
        console.error("FOCUS_DESTROY_OK")
        Qt.quit()
    } }
}
