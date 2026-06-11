#!/usr/bin/env qorejs
// Declarative TcpServer + TcpSocket — embedded echo server + client round-trip.
import QtQml 2.15
import Tui 1.0
import Qore 1.0 // TcpServer {} / TcpSocket {} — qorejs's async Qt bindings

Screen {
    id: root
    property string echoReply: ""

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true
        justifyContent: Tui.JustifyCenter
        alignItems: Tui.AlignCenter
        spacing: 1

        Label { text: "TcpServer + TcpSocket"; fg: 0x00FFFF }
        Label { id: serverStatus; text: "server: starting..."; fg: 0x888888 }
        Label { id: clientStatus; text: "client: waiting..."; fg: 0x888888 }
        Label { id: replyLabel;   text: ""; fg: 0x00FF88 }
    }

    TcpServer {
        id: server
        onNewConnection: {
            var client = server.nextPendingConnection();
            client.readyRead.connect(function() {
                client.write(client.readAll());
            });
            client.disconnected.connect(function() { client.close(); });
            serverStatus.text = "server: served client";
            serverStatus.fg = 0x00CC44;
        }
    }

    TcpSocket {
        id: sock
        onConnected: {
            clientStatus.text = "client: connected";
            clientStatus.fg = 0x00CC44;
            sock.write("hello from qorejs\n");
        }
        onReadyRead: {
            replyLabel.text = "reply: " + sock.readAll().toString().trim();
            sock.disconnectFromHost();
        }
        onDisconnected: {
            clientStatus.text = "client: disconnected";
            setTimeout(function() { exit(0); }, 1000);
        }
        onErrorOccurred: {
            clientStatus.text = "client error: " + sock.errorString();
            clientStatus.fg = 0xFF4444;
            setTimeout(function() { exit(1); }, 2000);
        }
    }

    Timer {
        interval: 300
        repeat: false
        running: true
        onTriggered: {
            server.listen("127.0.0.1", 0);
            serverStatus.text = "server: listening on :" + server.serverPort();
            serverStatus.fg = 0xFFFF00;
            sock.connectToHost("127.0.0.1", server.serverPort());
        }
    }
}
