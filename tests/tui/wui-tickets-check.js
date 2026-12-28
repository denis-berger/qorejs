// requires: httpserver sql
// Three browsers on examples/wui/tickets: ada, ben, and ben once more. Driven by
// test-wui-tickets.sh, which owns the server; who somebody is goes in as the web
// server in front would say it (QOREJS_PROXY_USER_HEADER=X-Remote-User).
//
//   qorejs wui-tickets-check.js <host:port>
var Dom = require('./fake-dom.js');
var tabs = require('./fake-tab.js').on(argv[1]), Tab = tabs.Tab, until = tabs.until;

var guard = setTimeout(function () { print("FAIL timeout"); exit(1); }, 30000);
function pass(msg) { print("PASS " + msg); }
function check(ok, msg) { if (!ok) throw new Error(msg); }

var ada = new Tab("ada", "/"), ben = new Tab("ben", "/"), other = new Tab("ben", "/ticket/1"), address;
function all3(fn) { return Promise.all([ada, ben, other].map(fn)); }

all3(function (t) { return t.sees(t.user); }).then(function () {
    return other.sees("There is no ticket 1.");
}).then(function () { return ben.sees("No tickets here."); }).then(function () {
    pass("an empty list, and a ticket that does not exist");

    return ada.click("A", "New ticket");
}).then(function () { return ada.click("BUTTON", "Create"); })
.then(function () { return ada.sees("A ticket needs a title."); })
.then(function () { return ada.write("heading", "The <b>door</b> squeaks"); })
.then(function () { return ada.click("BUTTON", "Create"); })
.then(function () { return ada.sees("#1 by ada"); }).then(function () {
    check(ada.address() === "/ticket/1", "ada is at " + ada.address());
    check(ada.find("H2", "The <b>door</b> squeaks"), "the title is not as it was written");
    pass("a new ticket: without a title refused, then shown at an address of its own");
    return Promise.all([ben.sees("The <b>door</b> squeaks"), ben.sees("1 open"), other.sees("#1 by ada")]);
}).then(function () {
    pass("the other tabs show it: the list, and the page that had no ticket");

    check(ada.find("BUTTON", "Edit"), "ada cannot change her ticket");
    check(!other.find("BUTTON", "Edit"), "ben gets a button to change ada's ticket");
    return other.write("comment", "Oil helps.");
}).then(function () { return other.click("BUTTON", "Add comment"); })
.then(function () { return Promise.all([ada.sees("Oil helps."), other.sees("Oil helps."), ben.sees("1 comment")]); })
.then(function () {
    return until("an empty field", function () {
        return Dom.all(other.doc.root, function (el) { return el.getAttribute("id") === "comment"; })[0].value === "";
    });
}).then(function () {
    pass("a comment: in both tabs that show the ticket, counted in the list");

    // Ada changes her ticket in two tabs. The one that saves second is told.
    other = new Tab("ada", "/ticket/1");
    return Promise.all([ada, other].map(function (t) {
        return t.click("BUTTON", "Edit").then(function () { return t.write("heading", "From tab " + (t === ada ? 1 : 2)); });
    }));
}).then(function () { return ada.click("BUTTON", "Save"); })
.then(function () { return ben.sees("From tab 1"); })
.then(function () { return other.click("BUTTON", "Save"); })
.then(function () { return other.sees("This ticket was changed while you were writing."); })
.then(function () {
    check(ben.text().indexOf("From tab 2") < 0, "the second one won");
    return other.click("BUTTON", "Cancel");
}).then(function () { return other.sees("From tab 1"); }).then(function () {
    pass("two changes at once: the second is refused, not lost without a word");

    var field = ben.find("INPUT");
    field.value = "TAB"; field.dispatch("input");
    return until("the search in the address", function () { return ben.address() === "/?state=open&q=TAB"; }); })
.then(function () { return ben.sees("From tab 1"); })
.then(function () { return ada.click("BUTTON", "Close ticket"); })
.then(function () { return Promise.all([ben.sees("No tickets here."), ben.sees("0 open"), other.sees("Open again")]); })
.then(function () { return ben.click("A", "Closed"); })
.then(function () { return ben.sees("From tab 1"); })
.then(function () {
    check(ben.address() === "/?state=closed&q=TAB", "ben is at " + ben.address());
    pass("search and filter are in the address; a closed ticket leaves the list of open ones");
    clearTimeout(guard);
    print("TICKETS OK");
    exit(0);
}).catch(function (e) { print("FAIL " + (e && e.message || e)); exit(1); });
