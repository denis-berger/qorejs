// requires: httpserver
// The small examples with a shared state (examples/wui/), used by two people. Driven by
// test-wui-examples.sh, which owns the server.
//
//   qorejs wui-examples-check.js <example> <host:port>
var Dom = require('./fake-dom.js');
var tabs = require('./fake-tab.js').on(argv[2]), Tab = tabs.Tab, until = tabs.until;

setTimeout(function () { print("FAIL timeout"); exit(1); }, 30000);
function pass(msg) { print("PASS " + msg); }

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

    // One device, a panel on the wall and a page on a phone.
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
        .then(function () { pass("too warm, too cold, and switched off"); });
    }
};

examples[argv[1]]().then(function () { print("EXAMPLE OK"); exit(0); },
                         function (e) { print("FAIL " + (e && e.message || e)); exit(1); });
