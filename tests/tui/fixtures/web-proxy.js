// A web server's proxy half, for test-wui-proxy.sh: passes every connection on to
// 127.0.0.1:<port> and adds the caller's address to X-Forwarded-For, as Apache and
// nginx do. argv: <port>. One request per connection (curl), then bytes both ways.
var { QTcpServer, QTcpSocket } = require('qore:network');

var server = new QTcpServer();
if (!server.listen("127.0.0.1", 0)) { print("proxy: " + server.errorString()); exit(1); }
print("proxy on " + server.serverPort());

var open = [];          // both ends of every connection, kept from the collector
server.newConnection.connect(function () {
    var down = server.nextPendingConnection(), up = new QTcpSocket();
    var pair = { down: down, up: up }, head = "", forwarded = false;
    open.push(pair);

    down.readyRead.connect(function () {
        if (forwarded) { up.write(down.readAll()); return; }
        head += String(down.readAll());
        var end = head.indexOf("\r\n\r\n");
        if (end < 0) return;
        forwarded = true;
        var claimed = [];
        var lines = head.slice(0, end).split("\r\n").filter(function (l) {
            var m = /^x-forwarded-for:\s*(.*)$/i.exec(l);
            if (m) claimed.push(m[1]);
            return !m;
        });
        lines.push("X-Forwarded-For: " + claimed.concat(down.peerAddress()).join(", "));
        up.write(lines.join("\r\n") + head.slice(end));
    });
    up.readyRead.connect(function () { down.write(up.readAll()); });
    function done() {
        open = open.filter(function (p) { return p !== pair; });
        down.disconnectFromHost();
        up.disconnectFromHost();
    }
    down.disconnected.connect(done);
    up.disconnected.connect(done);
    up.connectToHost("127.0.0.1", Number(argv[1]));
});
