// requires: httpserver
// The small examples with a shared state (examples/wui/), used by two people. Driven by
// test-wui-examples.sh, which owns the server.
//
//   qorejs wui-examples-check.js <example> <host:port>
var Dom = require('./fake-dom.js');
var tabs = require('./fake-tab.js').on(argv[2]), Tab = tabs.Tab, until = tabs.until;
var Wui = require('../../lib/web/wui.js');

setTimeout(function () { print("FAIL timeout"); exit(1); }, 30000);
function pass(msg) { print("PASS " + msg); }

// The terminal of the thermostat, in place of lib/wui/web/terminal.js: what was sent to it,
// without the colors and moves, and a way to type.
function cellar(target, panel, phone) {
    var output = "", terminal = null;
    Wui.hook("qore.terminal", {
        mounted: function () { terminal = this; this.emit("_opened", { cols: 60, rows: 12 }); },
        received: function (name, data) { if (name === "out") output += data; }
    });
    function shows(text) {
        return until("the terminal shows " + text, function () { return output.replace(/\x1b\[[0-9;:?]*[ -\/]*[@-~]/g, "").indexOf(text) >= 0; });
    }
    function type(keys) { output = ""; terminal.emit("_typed", keys); }
    new Tab("cellar", "/terminal");
    return Promise.all([shows("Living room"), shows("Off"), shows("25.0°"), shows("[ + ]")])
    .then(function () { type("+"); return target("25.5°"); })
    .then(function () { type("\t\r"); return target("26.0°"); })                       // to the button "+", Enter
    .then(function () { type("\t "); return Promise.all([panel.sees("Heating"), phone.sees("Heating"), shows("Heating")]); })
    .then(function () { output = ""; return phone.write("target", "9"); })
    .then(function () { return Promise.all([target("9.0°"), shows("Warm enough")]); })
    .then(function () { pass("the terminal in the cellar: keys, a button, the switch, and what the phone does"); });
}

var examples = {
    poll: function () {
        var ada = new Tab("ada", "/"), ben = new Tab("ben", "/");
        // An answer as it is shown: "Pizza | ada, ben | 100%", and a star before one's own.
        function row(tab, answer) {
            var button = Dom.all(tab.doc.root, function (el) { return el.tagName === "BUTTON" && el.text().indexOf(answer) === 0; })[0];
            var spans = Dom.all(button, function (el) { return el.tagName === "SPAN"; });
            return (button.getAttribute("aria-pressed") === "true" ? "*" : "") + [answer, spans[0].text(), spans[1].style.width].join(" | ");
        }
        function vote(tab, answer) {
            return until(answer, function () {
                return Dom.all(tab.doc.root, function (el) { return el.tagName === "BUTTON" && el.text().indexOf(answer) === 0; })[0];
            }).then(function (button) { button.dispatch("click"); });
        }
        function both(answer, adas, bens) {
            return Promise.all([[ada, adas], [ben, bens]].map(function (pair) {
                return until(pair[0].user + " has " + pair[1], function () { return row(pair[0], answer) === pair[1]; });
            }));
        }
        return Promise.all([ada.sees("0 votes, you are ada"), ben.sees("0 votes, you are ben")])
        .then(function () { return both("Pizza", "Pizza |  | 0%", "Pizza |  | 0%"); })
        .then(function () { return vote(ada, "Pizza"); })
        .then(function () { return both("Pizza", "*Pizza | ada | 100%", "Pizza | ada | 100%"); })
        .then(function () { return vote(ben, "Salad"); })
        .then(function () { return both("Pizza", "*Pizza | ada | 50%", "Pizza | ada | 50%"); })
        .then(function () { return both("Salad", "Salad | ben | 50%", "*Salad | ben | 50%"); })
        .then(function () { pass("a vote shows for both, and whose it is"); return vote(ben, "Pizza"); })
        .then(function () { return both("Pizza", "*Pizza | ada, ben | 100%", "*Pizza | ada, ben | 100%"); })
        .then(function () { return Promise.all([ada.sees("2 votes"), both("Salad", "Salad |  | 0%", "Salad |  | 0%")]); })
        .then(function () { pass("a second vote replaces the first"); });
    },

    // One device, a panel on the wall, a page on a phone and a terminal in the cellar.
    thermostat: function () {
        var panel = new Tab("panel", "/panel"), phone = new Tab("phone", "/");
        function slider() { return Dom.all(phone.doc.root, function (el) { return el.getAttribute("id") === "target"; })[0]; }
        function onOff() { return Dom.all(phone.doc.root, function (el) { return el.getAttribute("role") === "switch"; })[0]; }
        function button(label) {
            return Dom.all(panel.doc.root, function (el) { return el.getAttribute("aria-label") === label; })[0];
        }
        function target(text) {     // on both, and where the slider is
            return Promise.all([
                until("the panel shows " + text, function () { return panel.find("STRONG", text); }),
                until("the phone shows " + text, function () { return phone.find("STRONG", text) && Number(slider().value) === parseFloat(text); })
            ]);
        }
        function shown(tab) { return parseFloat(Dom.all(tab.doc.root, function (el) { return el.tagName === "P" && /°$/.test(el.text()); })[0].text()); }
        var before;
        return Promise.all([target("21.0°"), panel.sees("Heating"), phone.sees("Heating")])
        .then(function () { before = shown(phone); button("Warmer").dispatch("click"); button("Warmer").dispatch("click"); return target("22.0°"); })
        .then(function () { button("Cooler").dispatch("click"); return target("21.5°"); })
        .then(function () { pass("the buttons of the panel move the slider of the phone"); return phone.write("target", "30"); })
        .then(function () { return target("30.0°"); })
        .then(function () { button("Warmer").dispatch("click"); return until("later", function () { return shown(panel) > before && shown(phone) === shown(panel); }); })
        .then(function () { return target("30.0°"); })
        .then(function () { pass("the slider moves the panel; the device keeps its limit; it gets warmer"); return phone.write("target", "5"); })
        .then(function () { return Promise.all([target("5.0°"), panel.sees("Warm enough")]); })
        .then(function () { return phone.write("target", "25"); })
        .then(function () { return Promise.all([target("25.0°"), panel.sees("Heating")]); })
        .then(function () { onOff().checked = false; onOff().dispatch("change"); return Promise.all([panel.sees("Off"), phone.sees("Off")]); })
        .then(function () { pass("too warm, too cold, and switched off"); return cellar(target, panel, phone); });
    },

    // A form in two browsers: what is saved shows in both, what is only typed in one.
    settings: function () {
        var ada = new Tab("ada", "/"), ben = new Tab("ben", "/");
        function el(tab, id) { return Dom.all(tab.doc.root, function (e) { return e.getAttribute("id") === id; })[0]; }
        function has(tab, id, value) {
            return until(tab.user + " has " + id + " = " + value, function () { return el(tab, id).value === value; });
        }
        function wrong(tab, id, text) {
            return until(tab.user + ": " + id + " is wrong: " + text, function () { return el(tab, id + "-error").text() === text; });
        }
        function off(tab, text) { return until(text + " is off", function () { return tab.find("BUTTON", text).disabled; }); }
        function choose(tab, id, what, value) { el(tab, id)[what] = value; el(tab, id).dispatch("change"); }
        return Promise.all([has(ada, "name", "boiler-room"), has(ben, "interval", "10"), off(ada, "Save")])
        .then(function () { return ada.write("name", "attic"); })
        .then(function () { return Promise.all([ada.sees("1 change"), ben.write("interval", "5")]); })
        .then(function () { return Promise.all([ben.sees("1 change"), ada.click("BUTTON", "Save")]); })
        .then(function () { return Promise.all([has(ben, "name", "attic"), ada.sees("The network restarts"), ben.sees("Settings of attic")]); })
        .then(function () { return Promise.all([has(ben, "interval", "5"), has(ada, "interval", "10"), off(ada, "Discard")]); })
        .then(function () { pass("a saved field follows in the other browser, a changed one there stays"); return ben.click("BUTTON", "Discard"); })
        .then(function () { return Promise.all([has(ben, "interval", "10"), off(ben, "Discard")]); })
        .then(function () { return ben.write("interval", "7"); })
        .then(function () { return ben.sees("1 change"); })
        .then(function () { return ben.write("interval", "10"); })
        .then(function () { return off(ben, "Discard"); })
        .then(function () { pass("discarded, and changed back by hand: nothing to save"); return until("restarted", function () { return ada.text().indexOf("restarts") < 0; }); })
        .then(function () { return ada.write("name", "no spaces"); })
        .then(function () { choose(ada, "dhcp", "checked", false); return ada.sees("2 changes"); })
        .then(function () { return ada.write("gateway", "10.0.0.1"); })
        .then(function () { return ada.sees("3 changes"); })
        .then(function () { return ada.click("BUTTON", "Save"); })
        .then(function () {
            return Promise.all([wrong(ada, "name", "Letters, digits and hyphens, 63 at most."),
                                wrong(ada, "gateway", "Not in the same network as the address.")]);
        })
        .then(function () { return Promise.all([has(ben, "name", "attic"), has(ben, "gateway", "192.168.1.1"), ada.sees("3 changes")]); })
        .then(function () { pass("one mistake, and nothing is saved"); return ada.write("name", "cellar"); })
        .then(function () { return wrong(ada, "name", ""); })
        .then(function () { return ada.write("address", "10.0.0.300"); })
        .then(function () { return Promise.all([wrong(ada, "address", "Four numbers up to 255, such as 192.168.1.20."), wrong(ada, "gateway", "")]); })
        .then(function () { return ada.write("address", "10.0.7.20"); })
        .then(function () { return Promise.all([wrong(ada, "address", ""), wrong(ada, "gateway", "Not in the same network as the address.")]); })
        .then(function () { choose(ada, "mask", "value", "255.0.0.0"); return wrong(ada, "gateway", ""); })
        .then(function () { pass("a correction counts at once, also the one of another field"); return ada.click("BUTTON", "Save"); })
        .then(function () {
            return Promise.all([has(ben, "name", "cellar"), has(ben, "address", "10.0.7.20"), has(ben, "mask", "255.0.0.0"),
                                has(ben, "gateway", "10.0.0.1"), until("dhcp off", function () { return !el(ben, "dhcp").checked; })]);
        })
        .then(function () { pass("all of it at once"); });
    }
};

examples[argv[1]]().then(function () { print("EXAMPLE OK"); exit(0); },
                         function (e) { print("FAIL " + (e && e.message || e)); exit(1); });
