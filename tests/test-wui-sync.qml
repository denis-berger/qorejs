// The device half of a Wui page (lib/wui) against made-up browsers, in one process:
// what was found in plans/030-global-review.md, slice 4. `qorejs <this> <case>` runs one.
import QtQml
import Wui

QtObject {
    id: t

    // A browser: answers `env`, keeps the frames.
    component Peer: QtObject {
        signal message(string text)
        signal closed()
        property var frames: []
        property string loc: "/"
        property int closeAfter: -1             // frames until it is gone, inside send()
        function send(text) {
            var f = JSON.parse(text);
            if (f.t !== "schema") frames.push(f);
            if (f.t === "env") Qt.callLater(() => up({ t: "env", loc: loc, bp: -1 }));
            if (closeAfter > 0 && --closeAfter === 0) closed();
        }
        function up(f) { message(JSON.stringify(f)); }
        function go(l) { loc = l; up({ t: "loc", href: l }); }
        function click(title) { up({ t: "ev", id: find(title), name: "clicked", args: [] }); }
        function set(title, value, epoch) { up({ t: "set", id: find(title), name: "value", value: value, epoch: epoch || 0 }); }
        function take() { find(""); var f = frames; frames = []; return f; }
        // The id of the element with that title or text, as last inserted.
        property var ids: ({})
        function find(title) {
            frames.forEach(f => { if (f.t === "ins") { ids[f.props.title] = f.id; ids[f.props.text] = f.id; } });
            return ids[title] || -1;
        }
        // One word per frame: "home +login -2 nav:/x".
        function said() {
            return take().map(f => f.t === "ins" ? "+" + (f.props.text || f.props.title || f.tag) : f.t === "rm" ? "-"
                                 : f.t === "nav" ? (f.replace ? "replace:" : "nav:") + f.href
                                 : f.t === "prop" ? f.name + "=" + f.value + ("epoch" in f ? "!" : "") : f.t).join(" ");
        }
    }
    property Component peer: Component { Peer {} }

    property string current
    property int failed: 0
    function is(got, want, what) {
        if (got === want) return;
        failed++;
        console.log("FAIL " + current + ": " + what + "\n  got  " + got + "\n  want " + want);
    }

    // The shortest of three runs, in ms; 5 for anything shorter.
    function best(run, before) {
        var ms = 1e9;
        for (var i = 0; i < 3; i++) {
            if (before) before();
            var s = Date.now();
            run();
            ms = Math.min(ms, Date.now() - s);
        }
        return Math.max(ms, 5);
    }

    // Each case: a page, and steps with a turn of the event loop between them.
    // A step gets the page and two browsers, attached already.
    property var cases: ({
        "ping": [customProperty, [
            (p, a) => { a.take(); a.up({ t: "ping" }); is(a.said(), "pong", "answer"); is(p.viewers, 1, "no violation"); }]],

        "custom-property": [customProperty, [
            (p) => { is(/style="([^"]*)"/.exec(p.render("/", -2, "/").html)[1], "--1x: 1; --Accent: red; -webkit-order: 2; font-size: 2px;", "server render"); }]],

        "delegate-in-sync": [delegateInSync, [
            (p, a) => { a.take(); p.rows = [{ id: 9 }, { id: 1 }, { id: 2 }]; is(p.rep.count, 3, "rows"); is(p.rep.itemAt(1).text, "two 1", "the new delegate"); },
            (p, a) => { p.rows = [{ id: 2 }]; is(p.rep.count, 1, "rows after"); }]],

        "redirect": [redirect, [
            (p, a) => { a.take(); p.router.navigate("/admin"); is(a.said(), "nav:#/admin replace:#/login +login -", "frames"); is(p.router.path, "/login", "path"); }]],

        "hash-viewers": [hashViewers, [
            (p, a, b) => { is(a.said(), "env reset +page +X ready", "the viewer on #/x"); is(b.said(), "env reset +page +home ready", "the viewer on #/"); a.go("/#/"); is(a.said(), "- +home", "back to #/"); is(b.said(), "", "the other one"); },
            (p) => { var r = p.render("/", -2, "/#/x"); is(/X/.test(r.html) + " " + /home/.test(r.html) + " " + r.loc, "true false #/x", "server render of the remembered hash"); }], { a: "/#/x", b: "/" }],

        "disabled-controls": [disabledControls, [
            (p, a) => {
                ["in fieldset", "in second legend", "by attrs"].forEach(k => a.click(k));
                a.set("field in fieldset", "forged");
                is(p.log.join(), "", "controls of a disabled fieldset");
                ["in first legend", "div in fieldset"].forEach(k => a.click(k));
                is(p.log.join(), "in first legend,div in fieldset", "what a browser leaves enabled");
                p.log = []; a.take();
                a.set("read-only", "forged"); a.set("read-only area", "forged");
                a.up({ t: "ev", id: a.find("read-only"), name: "changed", args: ["forged", false] });
                is(p.log.join(), "", "read-only fields");
                is(a.said(), "value=server! value=!", "the browser is told what the device has");
                a.up({ t: "ev", id: a.find("read-only"), name: "enterPressed", args: ["server"] });
                a.up({ t: "set", id: a.find("read-only box"), name: "checked", value: true, epoch: 0 });
                is(p.log.join(), "enter server,checked", "what read-only does not stop in a browser"); }]],

        "offered-values": [offeredValues, [
            (p, a) => {
                ["nowhere", "disabled", "in disabled group"].forEach(v => a.set("select", v, 9));
                a.up({ t: "ev", id: a.find("select"), name: "changed", args: ["nowhere"] });
                is(p.log.join(), "", "not offered");
                ["5", "by text", "in group", ""].forEach(v => a.set("select", v, 9));
                is(p.log.join("|"), "5|by text|in group|", "offered");
                p.log = [];
                a.set("short", "four", 9); a.set("short", "abc", 9);
                a.set("shorten", "123456789", 9); a.set("shorten", "1234567890x", 9); a.set("number", "12345", 9);
                is(p.log.join(), "abc,123456789,12345", "maxLength"); }]],

        "corrected-value": [correctedValue, [
            (p, a, b) => {
                a.take(); b.take();
                a.set("in", " abc ");
                is(p.value, "ABC", "device"); is(a.said(), "value=ABC!", "the writer"); is(b.said(), "value=ABC!", "the other");
                a.set("in", " abcd ", 0); is(p.value, "ABC", "an edit made before the correction arrived");
                b.set("in", "DEF", 1); is(a.said(), "value=DEF", "a plain edit of the other"); is(b.said(), "", "is not echoed"); }]],

        "honest-races": [honestRaces, [
            (p, a) => {
                for (var i = 0; i < 60; i++) { p.rows = [i]; a.find(""); p.rows = []; a.take(); a.click("k" + i); }
                is(p.viewers, 1, "clicks on a button just removed");
                a.set("area", "kept"); a.take();
                for (i = 0; i < 30; i++) a.set("area", "x".repeat(65537), 99);
                is(p.viewers + p.value, "1kept", "a text of over 64 K"); is(a.take().length, 30, "the browser shows the old text again");
                for (i = 0; i < 30; i++) a.set("area", "x".repeat(200000), 99);
                is(p.viewers + p.value, "1kept", "a much longer one"); is(a.take().length, 30, "the browser shows the old text again"); },
            (p, a) => { for (var i = 0; i < 21; i++) a.up({ t: "ev", id: 100000, name: "clicked", args: [] }); is(p.viewers, 0, "an id that never was is a violation"); }]],

        "everyone-moves": [everyoneMoves, [
            (p, a, b) => { a.go("/x"); a.take(); b.take(); is(p.router.path, "/x", "the document follows"); p.router.navigate("/x"); is(b.said(), "nav:/x - +X +span", "a viewer elsewhere"); is(a.said(), "", "one who is there"); }]],

        "nested-route": [nestedRoute, [
            (p, a) => { is(a.said(), "env reset +page +div ready", "elsewhere"); p.router.navigate("/s/x"); is(a.said().split(" ").sort().join(" "), "+direct +div +in-div +in-row +outer nav:/s/x", "inside"); },
            (p, a) => { p.router.navigate("/s/y"); is(a.said(), "nav:/s/y - - -", "only the inner ones go"); }]],

        "capability-settles": [capabilitySettles, [
            (p, a, b) => { a.take(); b.take(); a.click("play"); is(a.said() + b.said(), "", "a click of a viewer without the element"); },
            (p, a, b) => { is(p.log.join(), "disconnected", "is rejected"); p.log = []; p.play(); is(b.frames.length, 1, "for all: the one who has it"); b.up({ t: "hook", id: b.frames[0].id, name: "_reply", data: { seq: b.frames[0].data.seq, ok: false, error: "x", reason: "denied" } }); },
            (p, a, b) => { is(p.log.join(), "denied", "failed everywhere it is"); p.log = []; p.play(); b.go("/"); },
            (p) => is(p.log.join(), "disconnected", "its viewer went elsewhere")], { a: "/", b: "/x" }],

        "list-cost": [listCost, [
            (p, a) => {
                var rows = (n) => t.best(() => p.rows = n, () => p.rows = 0);
                rows(50);
                var few = rows(150), many = rows(1500);
                is(many < 40 * few, true, "10 times the rows take " + few + " and " + many + " ms"); }], { a: "/x/1/2/3", b: "/x/1/2/3" }],

        "paths": [paths, [
            (p, a) => {
                a.take();
                ["a b", "a/b", "a?b", "a#b", "100%", "é"].forEach(id => {
                    p.router.navigate("/item/" + encodeURIComponent(id));
                    var href = a.take().filter(f => f.t === "nav")[0].href;
                    is(p.item.params.id, id, "capture"); is(p.router.path, "/item/" + id, "path");
                    p.router.navigate("/"); a.take(); a.go(href);
                    is(p.item.active && p.item.params.id, id, "after a reload of " + href); });
                p.router.navigate("/item/1#sec"); is(p.router.path, "/item/1", "a fragment"); }]],

        "markup": [markup, [
            (p) => {
                var html = (s) => { p.markup = s; return p.render("/", -1, "").html; };
                is(html("<b" + " x='1'".repeat(60000) + ">bold</b> tail").slice(-20), "<b>bold</b> tail</p>", "after a very long tag");
                is(html("<a ".repeat(3)).slice(-18), "&lt;a &lt;a &lt;a </p>".slice(-18), "text that looks like tags");
                ["<a ", "<b x=\""].forEach(s => {
                    var few = t.best(() => html(s.repeat(4000))), many = t.best(() => html(s.repeat(40000)));
                    is(many < 40 * few, true, "10 times the text take " + few + " and " + many + " ms"); });
                is(html("a<B CLASS=x onclick=y title='&lt;\"'>b</b x><script>c</script ><a href=javascript:d>e").replace(/^<p[^>]*>/, ""),
                   "a<b class=\"x\" title=\"&lt;&quot;\">b</b><a>e</a></p>", "the allow-list"); }]],

        "back": [everyoneMoves, [
            (p, a, b) => { a.take(); b.take(); a.click("back"); is(a.said() + "|" + b.said(), "back|", "only who clicked"); p.router.back(); is(a.said() + "|" + b.said(), "back|back", "from the device: all"); }]],

        "render-route": [everyoneMoves, [
            (p, a, b) => { a.closed(); b.closed(); is(/>X</.test(p.render("/x", -2, "").html), true, "rendered"); is(p.x.active, true, "waits for its browser"); for (var i = 0; i < 16; i++) p.render("/y/" + i, -2, ""); is(p.x.active, false, "not for ever"); }]],

        "closed-in-send": [everyoneMoves, [
            (p) => { p.guests = []; for (var i = 1; i < 14; i++) { var c = peer.createObject(p, { closeAfter: i }); p.guests.push(c); p.attach(c); c.go("/x"); c.go("/"); p.router.navigate("/x"); } },
            (p, a) => { is(p.guests.filter(c => c.closeAfter === 0).length > 6, true, "some were gone"); p.guests.forEach(c => c.closed()); is(p.viewers, 2, "viewers"); is(p.router.path, "/x", "path"); a.go("/"); is(p.router.path, "/", "path"); }]],

        "destroyed-child": [pushes, [
            (p) => { p.box.data.push(Qt.createQmlObject("import QtQml; Timer {}", p)); is(p.box.data.length, 1, "one"); p.box.data[0].destroy(); },
            (p) => { is(p.box.data.length, 0, "none"); is(p.box.data[0], undefined, "entry"); }]],

        "late-handler": [lateHandler, [
            (p, a) => { a.take(); p.button.clicked.connect(p.hit); },
            (p, a) => { is(JSON.stringify(a.take()), '[{"id":' + p.id2 + ',"listen":["clicked"],"t":"listen"}]', "connected"); a.up({ t: "ev", id: p.id2, name: "clicked", args: [] }); is(p.hits, 1, "it is handled"); p.button.clicked.disconnect(p.hit); },
            (p, a) => { is(JSON.stringify(a.take()), '[{"id":' + p.id2 + ',"listen":[],"t":"listen"}]', "disconnected"); p.con.target = p.button; },
            (p, a) => { is(a.take().length, 1, "a Connections"); p.con.target = null; for (var i = 0; i < 30; i++) a.up({ t: "ev", id: p.id2, name: "clicked", args: [] }); is(p.viewers + "," + p.hits, "1,1", "its target gone"); a.take(); p.button.tag = "a"; is(a.take().map(f => f.t + (f.tag || "") + (f.index || 0)).join(), "rm0,insa1", "another tag"); }]],

        "pushes-wait": [pushes, [
            (p, a) => { var d = p.made.createObject(null); for (var i = 0; i < 300; i++) d.push("tick", i); a.take(); p.box.data.push(d); is(a.take().filter(f => f.t === "push").length, 100, "pushes made before it was shown"); }]],

        "two-parents": [pushes, [
            (p, a) => { p.box.data.push(p.span); is(p.box.data.length + "," + p.other.data.length, "1,0", "one parent"); a.take(); p.span.text = "new"; is(a.said(), "text=new", "one element"); }]],

        "huge-numbers": [pushes, [
            (p, a) => { a.up({ t: "bp", index: 1e300 }); a.up({ t: "ev", id: 1e300, name: "clicked", args: [] }); a.up({ t: "ev", id: a.find("keys"), name: "keyPressed", args: ["a", 1e300] }); a.up({ t: "ev", id: a.find("keys"), name: "keyPressed", args: ["a", 1.5] }); is(p.keys, 0, "refused"); a.up({ t: "ev", id: a.find("keys"), name: "keyPressed", args: ["a", 3] }); is(p.keys, 3, "taken"); }]]
    })

    property Component delegateInSync: Component { Page {
        id: p1
        property var rows: [{ id: 1 }, { id: 2 }, { id: 3 }]
        property bool compact: false
        property alias rep: rep1
        property Component c1: Component { Li { text: "one " + modelData.id; Component.onCompleted: if (modelData.id === 9) p1.compact = true } }
        property Component c2: Component { Li { text: "two " + modelData.id } }
        Repeater { id: rep1; model: p1.rows; keyField: "id"; delegate: p1.compact ? p1.c2 : p1.c1 }
    } }
    property Component customProperty: Component { Page {
        Div { css: ({ "--Accent": "red", "--1x": 1, "fontSize": "2px", "WebkitOrder": 2 }) }
    } }
    property Component redirect: Component { Page {
        property alias router: r2
        Router { id: r2 }
        Route { path: "/"; delegate: Div { text: "home" } }
        Route { path: "/admin"; delegate: Div { text: "secret"; Component.onCompleted: r2.replace("/login") } }
        Route { path: "/login"; delegate: Div { text: "login" } }
    } }
    property Component hashViewers: Component { Page {
        broadcast: true
        Router { perViewer: true }
        Route { path: "/"; delegate: Div { text: "home" } }
        Route { path: "/x"; delegate: Div { text: "X" } }
    } }
    property Component disabledControls: Component { Page {
        id: p4
        property var log: []
        Fieldset {
            disabled: true
            Legend { Button { title: "in first legend"; onClicked: p4.log.push(title) } }
            Legend { Button { title: "in second legend"; onClicked: p4.log.push(title) } }
            Button { title: "in fieldset"; onClicked: p4.log.push(title) }
            Div { title: "div in fieldset"; onClicked: p4.log.push(title) }
            Div { Input { title: "field in fieldset"; onValueChanged: p4.log.push(value) } }
        }
        Button { title: "by attrs"; attrs: ({ disabled: true }); onClicked: p4.log.push(title) }
        Input { title: "read-only"; readOnly: true; value: "server"; onValueChanged: p4.log.push(value); onChanged: (v) => p4.log.push(v); onEnterPressed: (v) => p4.log.push("enter " + v) }
        Textarea { title: "read-only area"; readOnly: true; onValueChanged: p4.log.push(value) }
        Input { title: "read-only box"; type: Input.Checkbox; readOnly: true; onCheckedChanged: p4.log.push("checked") }
    } }
    property Component offeredValues: Component { Page {
        id: p5
        property var log: []
        Select {
            title: "select"
            onValueChanged: p5.log.push(value)
            onChanged: (v) => p5.log.push("changed " + v)
            Option { value: "" }
            Option { value: 5 }
            Option { text: " by   text " }
            Option { value: "disabled"; disabled: true }
            Optgroup { Option { value: "in group" } }
            Optgroup { disabled: true; Option { value: "in disabled group" } }
        }
        Input { title: "short"; maxLength: 3; onValueChanged: p5.log.push(value) }
        Input { title: "shorten"; maxLength: 3; value: "1234567890"; onValueChanged: p5.log.push(value) }
        Input { title: "number"; type: Input.Number; maxLength: 3; onValueChanged: p5.log.push(value) }
    } }
    property Component correctedValue: Component { Page {
        property alias value: in6.value
        broadcast: true
        Input { id: in6; title: "in"; onValueChanged: { var v = value.trim().toUpperCase(); if (v !== value) value = v; } }
    } }
    property Component honestRaces: Component { Page {
        id: p7
        property var rows: []
        property alias value: area7.value
        Repeater { model: p7.rows; delegate: Button { title: "k" + modelData; onClicked: {} } }
        Textarea { id: area7; title: "area"; onValueChanged: {} }
    } }
    property Component everyoneMoves: Component { Page {
        property alias router: r8
        property alias x: x8
        property var guests: []
        broadcast: true
        Router { id: r8; mode: Router.Path; perViewer: true }
        Button { title: "back"; onClicked: r8.back() }
        Route { path: "/"; delegate: Div { text: "home" } }
        Route { id: x8; path: "/x"; delegate: Div { text: "X"; Span {} } }
    } }
    property Component nestedRoute: Component { Page {
        property alias router: r9
        Router { id: r9; mode: Router.Path }
        Route { path: "/s/*"; delegate: Div {
            text: "outer"
            Div { Route { path: "/s/x"; delegate: Div { text: "in-div" } } }
            Route { path: "/s/x"; delegate: Div { text: "direct" } }
        } }
        Repeater { model: 1; delegate: Div { Route { path: "/s/x"; delegate: Div { text: "in-row" } } } }
    } }
    property Component capabilitySettles: Component { Page {
        id: p10
        property var log: []
        property var sound: null
        function play() { sound.play().then(() => log.push("done"), (e) => log.push(e.reason)); }
        broadcast: true
        Router { mode: Router.Path; perViewer: true }
        Button { title: "play"; onClicked: p10.play() }
        Route { path: "/x"; delegate: Div { SoundEffect { Component.onCompleted: p10.sound = this } } }
    } }
    property Component listCost: Component { Page {
        id: p11
        property int rows: 0
        broadcast: true
        Router { mode: Router.Path; perViewer: true }
        Route { path: "/x/:a/:b/:c"; delegate: Ul { Repeater { model: p11.rows; delegate: Li {} } } }
    } }
    property Component paths: Component { Page {
        property alias router: r12
        property alias item: item12
        Router { id: r12; mode: Router.Path }
        Route { id: item12; path: "/item/:id"; delegate: Div {} }
    } }
    property Component markup: Component { Page { property alias markup: m13.html; P { id: m13 } } }
    property Component lateHandler: Component { Page {
        id: p19
        property int hits: 0
        property alias button: b19
        property alias con: con19
        readonly property int id2: 3
        function hit() { hits++; }
        Div {}
        Button { id: b19 }
        Connections { id: con19; target: null; function onClicked() { p19.hits++; } }
    } }
    property Component pushes: Component { Page {
        id: p20
        property int keys: 0
        property alias box: box20
        property alias span: span20
        property alias other: other20
        property Component made: Component { Div { hook: "h" } }
        Viewport {}
        Div { id: box20 }
        Div { id: other20; Span { id: span20; text: "old" } }
        Div { title: "keys"; onKeyPressed: (k, m) => p20.keys = m }
    } }

    // --- the runner: one timer turn per step
    property var todo: []
    property var page: null
    property var a: null
    property var b: null
    property Timer turn: Timer { interval: 5; onTriggered: t.next() }
    function next() {
        if (!todo.length) {
            if (page) page.destroy();
            page = null;
            var name = names.shift();
            if (name === undefined) {
                console.log(failed ? failed + " failed" : "wui sync ok");
                Qt.exit(failed ? 1 : 0);
                return;
            }
            current = name;
            var c = cases[name];
            if (!c) {
                console.log("no case '" + name + "'");
                Qt.exit(1);
                return;
            }
            var at = c[2] || {};
            page = c[0].createObject(null);
            a = peer.createObject(page, { loc: at.a || "/" });
            b = peer.createObject(page, { loc: at.b || "/" });
            page.attach(a);
            if (page.broadcast) page.attach(b);
            todo = [() => {}, () => {}].concat(c[1]);
        } else {
            var step = todo.shift();
            try { step(page, a, b); } catch (e) { failed++; console.log("FAIL " + current + ": " + e + "\n" + e.stack); }
        }
        turn.start();
    }
    property var names: argv.length > 1 ? argv.slice(1) : Object.keys(cases)
    Component.onCompleted: next()
}
