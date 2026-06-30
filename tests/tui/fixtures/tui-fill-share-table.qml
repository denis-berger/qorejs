import QtQml
import Tui

// Fill-share for a second widget: a fillHeight Table (the most complex measure —
// height = count + header row) in a vertical stack must share the bounded axis
// with siblings, like the List in tui-fill-share.qml. We assert:
//   - BOTH a leading header Label and a trailing footer Label are visible.
//   - The Table's own column header ("K") renders and stays put (sticky header).
//   - The Table yielded space (height strictly below the screen) yet scrolls.
//   - Jumping currentIndex to the end brings the last row into view, drops the
//     first, and keeps BOTH the column header and the footer visible.

Screen {
    id: root

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true

        Label { text: "HEADER" }

        Table {
            id: body
            Tui.fillWidth: true
            Tui.fillHeight: true
            showHeader: true
            columns: [ { header: "K", width: 8, key: "k" } ]
            model: {
                var a = []
                for (var i = 0; i < 50; ++i) a.push({ k: "row " + i })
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
        check(s.indexOf("HEADER") >= 0, "header label not visible", s)
        check(s.indexOf("FOOTER") >= 0, "footer not visible (share-axis regression)", s)
        check(s.indexOf("K") >= 0, "table column header not visible", s)
        check(body.height > 0 && body.height < root.rows,
              "table did not yield space to share the axis: h=" + body.height
                  + " rows=" + root.rows, "")

        // Bounded ⇒ scrollable: jump to the end, the window shifts under the
        // sticky column header.
        body.currentIndex = 49
        setTimeout(function() {
            var s2 = root.inspect()
            check(s2.indexOf("row 49") >= 0, "row 49 not scrolled into view", s2)
            check(s2.indexOf("row 0") < 0, "row 0 still visible — did not scroll", s2)
            check(s2.indexOf("K") >= 0, "column header vanished after scroll", s2)
            check(s2.indexOf("FOOTER") >= 0, "footer vanished after scroll", s2)
            console.error("FILL_SHARE_TABLE_OK")
            exit(0)
        }, 30)
    }, 30)

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1) } }
}
