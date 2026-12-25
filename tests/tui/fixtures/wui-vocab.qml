// Vocabulary completion (plans/020-wui.md §9.19a), driven by wui-dom-check.js
// vocab: SVG namespace inherited from the parent (typed and generic tags,
// foreignObject back to HTML), SVG class/attribute case, the stateful
// Details write-back, Progress/Meter, and the server-side first paint.
import QtQml
import Wui

Page {
    id: page
    title: "vocab"
    property real level: 0.25
    property bool opened: false
    property int toggles: 0

    Svg {
        attrs: ({ "data-k": "svg" })
        viewBox: "0 0 100 100"; width: 100; height: 100
        classes: ["gauge"]
        Circle { attrs: ({ "data-k": "ring" }); cx: 50; cy: 50; r: 40
                 fill: "none"; stroke: "#888"; strokeWidth: 3; classes: ["ok"] }
        Path { attrs: ({ "data-k": "arc" }); d: "M50 10 A40 40 0 0 1 " + (50 + 40 * page.level) + " 50" }
        Text { attrs: ({ "data-k": "label" }); x: 50; y: 55; textAnchor: "middle"; text: Math.round(page.level * 100) + "%" }
        Element { tag: "linearGradient"; attrs: ({ "data-k": "grad", id: "g1" })
            Element { tag: "stop"; attrs: ({ "data-k": "stop", offset: "0" }) } }
        Element { tag: "foreignObject"; attrs: ({ "data-k": "fo" })
            Div { attrs: ({ "data-k": "inner" }); text: "html again" } }
    }
    Details {
        attrs: ({ "data-k": "details" })
        open: page.opened
        onOpenChanged: page.opened = open
        onToggled: (o) => page.toggles++
        Summary { text: "more" }
        P { text: "hidden" }
    }
    Progress { attrs: ({ "data-k": "busy" }) }
    Progress { attrs: ({ "data-k": "prog" }); value: page.level; max: 1 }
    Meter { attrs: ({ "data-k": "meter" }); value: 0.9; low: 0.3; high: 0.8; max: 1 }
    Fieldset { attrs: ({ "data-k": "fs" }); disabled: true; Legend { text: "group" } }
    Button { attrs: ({ "data-k": "bump" }); text: "bump"; onClicked: page.level = 0.5 }
    P { attrs: ({ "data-k": "state" }); text: "opened=" + page.opened + " toggles=" + page.toggles }
}
