import QtQml
import Tui

// A List is not larger than the screen: with 100 rows it scrolls (currentIndex = 99 shows the last,
// not the first), and a row of 200 characters is cut.

Screen {
    id: root

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true

        List {
            id: tall
            Tui.fillWidth: true
            Tui.fillHeight: true
            model: {
                var a = []
                for (var i = 0; i < 100; ++i) a.push("row " + i)
                return a
            }
        }

        List {
            id: wide
            Tui.fillWidth: true
            model: [ "X".repeat(200) ]
        }
    }

    function check(cond, msg, snap) {
        if (!cond) { console.error("FAIL: " + msg);
                     console.error("  snap: " + JSON.stringify(snap)); exit(1) }
    }

    Component.onCompleted: setTimeout(function() {
        // Clamped to the viewport: far smaller than the 100-row / 200-cell
        // content (a stale measure would report the full content extent).
        check(tall.height > 0 && tall.height <= root.rows + 1 && tall.height < tall.count,
              "tall list not height-bounded: h=" + tall.height + " count=" + tall.count, "")
        check(wide.width > 0 && wide.width <= root.columns,
              "wide list not width-bounded: w=" + wide.width + " cols=" + root.columns, "")

        // Bounded ⇒ scrollable: jump to the end, the window shifts down to it
        // (row 0 leaves the viewport, a high row scrolls into view).
        tall.currentIndex = 99
        setTimeout(function() {
            var s = root.inspect()
            check(s.indexOf("row 90") >= 0, "row 90 not scrolled into view", s)
            check(s.indexOf("row 0") < 0, "row 0 still visible — did not scroll", s)
            console.error("MEASURE_CLAMP_OK")
            exit(0)
        }, 30)
    }, 30)

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1) } }
}
