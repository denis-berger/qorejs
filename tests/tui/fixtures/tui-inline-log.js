// A region that comes and goes: what is logged meanwhile reaches `Log` too, and a handler
// that was installed after it still gets the messages when it is gone.
var c = Qt.createComponent("file://" + __dirname + "/tui-inline-one.qml"), region = c.createObject(null);
if (!region) throw new Error(c.errorString());
var worker = new Worker(__dirname + "/tui-inline-log-worker.js");
Log.get("n").err("while it is open");
var first = repl.evaluateLogged("console.log('one')").log;
worker.onmessage = function () {
    region.destroy();
    setTimeout(function () {
        var second = repl.evaluateLogged("console.log('two')").log;
        Log.get("n").wrn("after");
        var h = Log.history().filter(r => /while it is open|after|from the worker/.test(r.msg)).map(r => r.msg).sort();
        console.error("RESULT " + JSON.stringify([first, second, h]));
        exit(0);
    }, 50);
};
setTimeout(function () { console.error("timeout"); exit(1); }, 5000);
