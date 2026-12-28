// Wui documents in a browser page, without a server (plans/034-wui-github-pages.md) —
// qrc:/qorejs/wasm-wui.js, ?app=wui or `window.__qoreApp = "wui"`. This is the engine's
// half; the page's is site/. Documents run here, one Session per pane as in
// serve-web-host.js, and the patcher (wui.js) in the pane. What is between them is a
// channel (wasm/wui-in-page-channel.*) instead of a socket.
//
// The page orders on the channel "control":
//   { run: 7, files: { "app.qml": text, "tickets.qml": text }, app: "app.qml",
//     shared: "tickets.qml", panes: [{ name: "7a", user: "ada" }, { name: "7b", user: "ben" }] }
// ends what ran before and shows app in every pane, with the pane's name as the name of
// its channel. `user` is Page.principal, "" for nobody; `shared` is the document that
// --shared-state would name, or "". The answer is { run: 7, error: "" }, or what is wrong.
// Names must be new each time: what an old pane still has to say goes nowhere then. With no
// panes nothing runs any more.
//
// No async/await (quirk #2).
var publisher = require(":/qorejs/state-publisher.js");

var control = WuiChannels.make("control");
var live = [];                  // { name, session, peer }: a Session is GC-owned, hold every one
var state = null;               // the shared document, from share()

// Mounted files stay until the end, and every folder of them makes the next run slower: the
// same files (Restart, back to an earlier example) are mounted once.
var mounted = Object.create(null);          // the files as JSON -> their folder
function mount(files) {
    var key = JSON.stringify(files);
    return mounted[key] || (mounted[key] = __qoreMountFiles(files));
}

function stop() {
    live.splice(0).forEach(function (pane) {
        pane.session.destroy();
        if (pane.peer) state.leave(pane.peer);
        WuiChannels.drop(pane.name);
    });
    if (state) state.document.destroy();
    state = null;
}

function show(url, app, pane) {
    var session = new Session();
    if (!session.valid) return session.errorString;
    live.push({ name: pane.name, session: session, peer: state ? state.join(session) : null });
    session.quitRequested.connect(function () { print("Qt.quit(): there is nothing to end here, the document goes on."); });
    // Initial properties: the Page starts syncing once it is complete.
    if (!session.load(url, { channel: WuiChannels.make(pane.name), principal: pane.user })) return session.errorString;
    if (session.get("tag") !== "page") return app + " is not rooted in a Wui Page: nothing to render";
    return "";
}

function run(order) {
    stop();
    if (!order.panes.length) return "";
    var dir = "qrc" + mount(order.files) + "/", error = "";
    if (order.shared) {
        var made = publisher.share(dir + order.shared, order.shared, { log: console.warn, mount: mount });
        if (made.error) error = made.error;
        else state = made;
    }
    if (!error) order.panes.some(function (pane) { return error = show(dir + order.app, order.app, pane); });
    if (error) stop();
    return error.split(dir).join("").trim();    // "todo.qml:3 Nope is not a type"
}

control.message.connect(function (text) {
    var order = JSON.parse(text), error;
    try { error = run(order); } catch (e) { error = String(e && e.message || e); }
    control.send(JSON.stringify({ run: order.run, error: error }));
});
