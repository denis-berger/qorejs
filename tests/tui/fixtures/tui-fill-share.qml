import QtQml
import Tui

// A List with fillHeight between two Labels takes what they leave. The height of all its rows must
// not push the one below it out of the screen. And it still scrolls.

Screen {
    id: root

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true

        Label { text: "HEADER" }

        List {
            id: body
            Tui.fillWidth: true
            Tui.fillHeight: true
            model: {
                var a = []
                for (var i = 0; i < 50; ++i) a.push("item " + i)
                return a
            }
        }

        Label { text: "FOOTER" }
    }

    function check(cond, msg, snap) {
        if (!cond) { console.error("FAIL: " + msg);
                     console.error("  snap: " + JSON.stringify(snap)); exit(1) }
    }

    Component.onCompleted: setTimeout(function() {
        var s = root.inspect()
        check(s.indexOf("HEADER") >= 0, "header not visible", s)
        check(s.indexOf("FOOTER") >= 0, "footer not visible (share-axis regression)", s)
        check(body.height > 0 && body.height < root.rows,
              "body did not yield space to share the axis: h=" + body.height
                  + " rows=" + root.rows, "")

        // Bounded ⇒ scrollable: jump to the end, the window shifts down to it.
        body.currentIndex = 49
        setTimeout(function() {
            var s2 = root.inspect()
            check(s2.indexOf("item 49") >= 0, "item 49 not scrolled into view", s2)
            check(s2.indexOf("item 0") < 0, "item 0 still visible — did not scroll", s2)
            check(s2.indexOf("FOOTER") >= 0, "footer vanished after scroll", s2)
            console.error("FILL_SHARE_OK")
            exit(0)
        }, 30)
    }, 30)

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1) } }
}
