// Wui documents in a browser page, without a server (plans/034-wui-github-pages.md) —
// qrc:/qorejs/wasm-wui.js, ?app=wui or `window.__qoreApp = "wui"`. This is the engine's
// half; the page's is site/. Documents run here, one Session per pane as in
// serve-web-host.js, and the patcher (wui.js) in the pane. What is between them is a
// channel (wasm/wui-in-page-channel.*) instead of a socket.
//
// The page orders on the channel "control":
//   { run: 7, files: { "todo.qml": text }, app: "todo.qml", panes: ["7a"] }
// ends what ran before and shows app in every pane, with the pane's name as the name of
// its channel. The answer is { run: 7, error: "" }, or what is wrong with the document.
// Names must be new each time: what an old pane still has to say goes nowhere then. With no
// panes nothing runs any more.
//
// No async/await (quirk #2).
var control = WuiChannels.make("control");
var live = [];                  // { name, session }: a Session is GC-owned, hold every one

// Mounted files stay until the end, and every folder of them makes the next run slower: the
// same files (Restart, back to an earlier example) are mounted once.
var mounted = Object.create(null);          // the files as JSON -> their folder
function mount(files) {
    var key = JSON.stringify(files);
    return mounted[key] || (mounted[key] = "qrc" + __qoreMountFiles(files) + "/");
}

function stop() {
    live.splice(0).forEach(function (pane) {
        pane.session.destroy();
        WuiChannels.drop(pane.name);
    });
}

function show(url, app, name) {
    var session = new Session();
    if (!session.valid) return session.errorString;
    live.push({ name: name, session: session });
    // An initial property: the Page starts syncing once it is complete.
    if (!session.load(url, { channel: WuiChannels.make(name) })) return session.errorString;
    if (session.get("tag") !== "page") return app + " is not rooted in a Wui Page: nothing to render";
    return "";
}

function run(order) {
    stop();
    if (!order.panes.length) return "";
    var dir = mount(order.files), error = "";
    order.panes.some(function (name) { return error = show(dir + order.app, order.app, name); });
    if (error) stop();
    return error.split(dir).join("").trim();    // "todo.qml:3 Nope is not a type"
}

control.message.connect(function (text) {
    var order = JSON.parse(text), error;
    try { error = run(order); } catch (e) { error = String(e && e.message || e); }
    control.send(JSON.stringify({ run: order.run, error: error }));
});
