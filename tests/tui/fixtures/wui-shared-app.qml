import QtQml
import Wui
import State
import Device as Old                // the older name of the same module

// One tab on a state document all tabs share. Driven by test-wui-shared-state.sh.
Page {
    id: page
    property var rows: []
    property string heard: "-"
    property string answer: "-"
    function reload() { tickets.find("").then(r => page.rows = r) }
    function ask(promise) { promise.then(v => page.answer = "ok " + v).catch(e => page.answer = "error " + e.message) }
    Component.onCompleted: reload()

    Tickets {
        id: tickets
        onChanged: (what, id) => { page.heard = what + " " + id; page.reload() }
    }
    Old.Tickets { id: old }

    P { text: "instance " + tickets.instance }
    P { text: "count " + tickets.count + "/" + old.count }
    P { text: "level " + tickets.level + ";" }
    P { text: "remote " + Remote.connected + " " + Remote.state + " " + Remote.transport + " " + (Remote === Old.Remote) }
    P { text: "heard " + page.heard + ";" }
    P { text: "answer " + page.answer + ";" }
    P { text: "hidden " + typeof tickets._rows }
    Ul { Repeater { model: page.rows; keyField: "id"; delegate: Li { text: "row " + modelData.id + " " + modelData.title } } }
    Button { attrs: ({ "data-k": "add" });    text: "add";    onClicked: page.ask(tickets.add("second")) }
    Button { attrs: ({ "data-k": "level" });  text: "level";  onClicked: tickets.setLevel(50) }
    Button { attrs: ({ "data-k": "slow" });   text: "slow";   onClicked: page.ask(tickets.slow(21)) }
    Button { attrs: ({ "data-k": "broken" }); text: "broken"; onClicked: page.ask(tickets.broken()) }
    Button { attrs: ({ "data-k": "slowBroken" }); text: "slow broken"; onClicked: page.ask(tickets.slowBroken()) }
}
