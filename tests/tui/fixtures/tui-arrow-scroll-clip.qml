import QtQml
import Tui

// The arrow keys must not go to what is scrolled out of sight. The ScrollView shows v6 to v10 of
// 12 buttons; Up from `anchor` below it has to go to one of these. By its row inside of the
// ScrollView, v4 would be right above.

Screen {
    id: root
    property string log: ""
    function gain(name) { root.log += name + ";" }

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true

        ScrollView {
            id: sv
            Tui.preferredWidth: 12
            Tui.preferredHeight: 5
            contentHeight: 12

            Vbox {
                Repeater {
                    model: 12
                    delegate: Button {
                        text: "v" + index
                        focus: true
                        Tui.preferredHeight: 1
                        onActiveFocusChanged: if (activeFocus) root.gain("v" + index)
                    }
                }
            }
        }

        Button {
            id: anchor
            text: "anchor"
            focus: true
            Tui.preferredHeight: 1
            onActiveFocusChanged: if (activeFocus) root.gain("anchor")
        }
    }

    // Apply the scroll offset and grab focus after the first layout pass, so
    // clampScroll() sees the real viewport/content sizes.  Only then announce
    // READY so the driver starts sending keys against the scrolled view.
    Timer {
        interval: 150; running: true; repeat: false
        onTriggered: {
            sv.scrollY = 6
            anchor.focus = false
            anchor.focus = true
            console.log("SCROLLY:" + sv.scrollY)
            console.log("READY")
        }
    }

    onKeyPressed: function(key, text) {
        if (key === Key.Enter) {
            console.log("LOG:" + root.log)
            if (sv.scrollY !== 6) {
                console.log("FAIL: scrollY not applied: " + sv.scrollY)
                exit(1)
                return
            }
            // Navigate up from the anchor: focus must land on a button that is
            // actually inside the viewport (v6..v10), never a clipped one.
            var entries = root.log.split(";").filter(function(e) { return e !== "" })
            var last = entries[entries.length - 1]
            var prev = entries[entries.length - 2]
            var n = last.charAt(0) === "v" ? parseInt(last.substring(1)) : -1
            var ok = prev === "anchor" && n >= 6 && n <= 10
            if (ok) {
                console.log("ARROW_SCROLL_CLIP_OK")
                exit(0)
            } else {
                console.log("FAIL: " + root.log)
                exit(1)
            }
        }
    }

    onInterrupted: exit(1)
    Timer { interval: 5000; running: true; onTriggered: { console.log("FAIL: timeout"); exit(1) } }
}
