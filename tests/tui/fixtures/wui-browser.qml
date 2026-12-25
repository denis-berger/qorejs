// What only a real browser does (test-wui-rung1.sh, in Chrome): it shows values its
// own way, picks options, ticks and follows links by itself. `state` is what the
// document has.
import QtQml
import Wui

Page {
    id: page
    title: "browser"
    property int clicks: 0
    property var options: ["a", "b"]
    property var writes: []
    function wrote(what) { writes = writes.concat([what]) }

    Input { id: range; attrs: ({ "data-k": "range" }); type: Input.Range; min: "0"; max: "200"; step: "10"; value: "137"; onValueChanged: page.wrote("range") }
    Input { id: color; attrs: ({ "data-k": "color" }); type: Input.Color; onValueChanged: page.wrote("color") }
    Select {
        id: select
        attrs: ({ "data-k": "select" })
        value: "c"
        onValueChanged: page.wrote("select")
        Repeater { model: page.options; delegate: Option { required property var modelData; value: modelData; text: modelData } }
    }
    Input { id: r1; attrs: ({ "data-k": "r1" }); type: Input.Radio; name: "r"; checked: true }
    Input { id: r2; attrs: ({ "data-k": "r2" }); type: Input.Radio; name: "r" }
    Div {
        attrs: ({ "data-k": "row", "not good": "x" })
        css: ({ "--Accent": "red" })
        onClicked: page.clicks++
        Label { attrs: ({ "data-k": "label" }); text: "tick"; Input { id: box; attrs: ({ "data-k": "box" }); type: Input.Checkbox } }
        A { attrs: ({ "data-k": "link" }); href: "#there"; text: "link" }
    }
    Button { attrs: ({ "data-k": "more" }); text: "more"; onClicked: page.options = ["a", "b", "c"] }
    P { attrs: ({ "data-k": "state" }); text: [range.value, color.value, select.value, r1.checked, r2.checked, box.checked, page.clicks, page.writes.join("+")].join() }
}
