import QtQml
import Tui

// tui-fill-share.qml in a row: a List with fillWidth leaves room for the Label beside it, and
// still scrolls.

Screen {
    id: root

    Hbox {
        Tui.fillWidth: true
        Tui.fillHeight: true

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

        Label { text: "SIDE" }
    }

    function check(cond, msg, snap) {
        if (!cond) { console.error("FAIL: " + msg);
                     console.error("  snap: " + JSON.stringify(snap)); exit(1) }
    }

    Component.onCompleted: setTimeout(function() {
        var s = root.inspect()
        check(s.indexOf("SIDE") >= 0, "sidebar not visible (row share-axis regression)", s)
        check(body.width > 0 && body.width < root.columns,
              "body did not yield width to share the row: w=" + body.width
                  + " cols=" + root.columns, "")

        // The List still scrolls (vertically) within its bounded viewport.
        body.currentIndex = 49
        setTimeout(function() {
            var s2 = root.inspect()
            check(s2.indexOf("item 49") >= 0, "item 49 not scrolled into view", s2)
            check(s2.indexOf("item 0") < 0, "item 0 still visible — did not scroll", s2)
            check(s2.indexOf("SIDE") >= 0, "sidebar vanished after scroll", s2)
            console.error("FILL_SHARE_H_OK")
            exit(0)
        }, 30)
    }, 30)

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1) } }
}
