import QtQml
import Wui

// For test-wui-terminal.js: a page with a terminal for a Tui screen and one for a stream,
// and a made-up browser for it.
Page {
    id: page
    property alias term: term
    property alias log: log
    property QtObject tui: null
    property string heard
    property Component screen: Component { WuiTerminalScreen {} }

    Terminal { id: term; title: "term"; onTyped: (text) => page.heard += text }
    Terminal { id: log; title: "log" }

    function another() { tui = screen.createObject(page, { ttyDevice: term.device }); }
    function drop() { tui.destroy(); }
    Component.onCompleted: another()

    property Component peer: Component {
        QtObject {
            id: peer
            signal message(string text)
            signal closed()
            property var ids: ({})
            property string got
            property int count: 0
            function send(text) {
                var f = JSON.parse(text);
                if (f.t === "ins") ids[f.props.title] = f.id;
                if (f.t === "env") Qt.callLater(() => say({ t: "env", loc: "/", bp: -1 }));
                if (f.t !== "push") return;
                count++;
                got += f.name === "out" ? f.data : "<" + f.name + ">";
            }
            function say(f) { message(JSON.stringify(f)); }
            function to(el, name, data) { say({ t: "hook", id: ids[el.title], name: name, data: data }); }
            function up(name, data) { to(term, name, data); }
            function out() { var s = got; got = ""; count = 0; return s; }
            function leave() { closed(); }
        }
    }
    function browser() {
        var b = peer.createObject(page);
        attach(b);
        return b;
    }
}
