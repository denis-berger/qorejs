// Capabilities with --broadcast (plans/020-wui.md §9.12a rule 14): a call in a click is for whoever
// clicked, one in a Timer for all, and the first that can do it answers. If the one viewer goes,
// the call fails, though others stay. There is no PositionSource.
import QtQml
import Wui

Page {
    id: page
    title: "caps-bcast"
    property var lines: []
    function note(s) { lines = lines.concat([s]); }

    Clipboard { id: clip }
    function report(tag, p) {
        p.then((v) => page.note(tag + " ok " + JSON.stringify(v)),
               (e) => page.note(tag + " err " + JSON.stringify(e)));
    }

    Button { attrs: ({ "data-k": "mine" }); text: "mine"; onClicked: page.report("mine", clip.writeText("one")) }
    Button { attrs: ({ "data-k": "later" }); text: "later"; onClicked: tm.start() }
    Timer { id: tm; interval: 10; onTriggered: page.report("all", clip.writeText("all")) }

    // A state element: refused on a broadcast page, the browser never asked.
    PositionSource { id: gps; active: true }
    Button { attrs: ({ "data-k": "gps-once" }); text: "once"; onClicked: page.report("gps", gps.update(500)) }
    P { attrs: ({ "data-k": "pview" }); text: gps.permission + "/" + gps.reason + "/" + gps.available }

    P { attrs: ({ "data-k": "viewers" }); text: String(page.viewers) }
    Pre { attrs: ({ "data-k": "log" }); text: page.lines.join("\n") }
}
