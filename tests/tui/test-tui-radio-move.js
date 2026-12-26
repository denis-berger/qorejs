// A RadioButton that leaves its set is a button of its own: it asked the set it had been
// in for its look and when it was checked, also after that one was destroyed.
var t = require("./tui-cases.js"), check = t.check;

t.run([
    function () {
        t.screen("mouseMode: Screen.Implicit; property alias set: set; property alias a: a; property alias other: other\n"
            + "RadioSet { id: set; RadioButton { id: a; text: 'a' } RadioButton { text: 'b' } }\n"
            + "Vbox { id: other }");
    },
    function (s) {
        check("in the set", t.rows(), ["(•) a", "( ) b"]);
        s.other.adopt(s.a);
        s.set.destroy();
    },
    function (s) {
        check("moved, the set is gone", t.rows(), ["(•) a"]);
        s.a.checked = false;
        s.a.checked = true;
        check("no focus of the set it was in", s.a.highlighted, false);
        s.a.checked = false;
        t.click(1, 0);
    },
    function (s) { check("a click checks it", s.a.checked, true); }
]);
