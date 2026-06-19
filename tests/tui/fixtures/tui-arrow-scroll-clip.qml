import QtQml 2.15
import Tui 1.0

// Directional focus navigation must ignore focusable items scrolled out of a
// ScrollView's viewport.
//
// Layout (vertical):
//   ScrollView  — 5 rows tall, content 12 rows, holds buttons v0..v11.
//                 Scrolled to scrollY=6, so only v6..v10 are inside the
//                 viewport; v0..v5 are clipped above, v11 below.
//   anchor      — a focusable button just below the ScrollView.
//
// Pressing Up from the anchor must land on a *visible* button (v6..v10),
// never on a clipped-out one.  Before the viewport-clip fix, the clipped
// buttons carried raw content-local coordinates: v4 (content row 4) sat
// directly "above" the anchor and was selected, even though it is scrolled
// out of sight.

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
