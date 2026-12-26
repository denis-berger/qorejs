// For test-tui-tty.sh: a script that handles SIGTERM itself and then opens a screen.
onSignal("SIGTERM", function () {
    var f = new QFile(argv[1]);
    f.open(QIODevice.WriteOnly);
    f.write("handler ran");
    f.close();
    exit(3);
});
var comp = Qt.createComponent("file://" + __dirname + "/tui-utf8.qml");
if (comp.status === 3) { console.error(comp.errorString()); exit(1); }
var ui = comp.createObject(null);
