import QtQml 2.15
import Tui 1.0
import Qore 1.0 // TcpServer {} / TcpSocket {} — qorejs's async Qt bindings

// TcpServer {} + TcpSocket {} declarative echo round-trip.
Screen {
    id: root
    property int pass: 0

    TcpServer {
        id: server
        onNewConnection: {
            var client = server.nextPendingConnection();
            client.readyRead.connect(function() {
                client.write(client.readAll());
            });
            client.disconnected.connect(function() { client.close(); });
        }
    }

    TcpSocket {
        id: sock
        onConnected: { sock.write("qml echo\n"); }
        onReadyRead: {
            var reply = sock.readAll().toString().trim();
            if (reply !== "qml echo") {
                console.error("FAIL: expected 'qml echo', got", JSON.stringify(reply));
                exit(1);
            }
            root.pass++;
            sock.disconnectFromHost();
        }
        onDisconnected: {
            server.close();
            if (root.pass === 1) {
                console.error("TCPSERVER_OK");
                exit(0);
            }
        }
        onErrorOccurred: {
            console.error("FAIL: socket error -", sock.errorString());
            exit(1);
        }
    }

    Timer {
        interval: 100; repeat: false; running: true
        onTriggered: {
            server.listen("127.0.0.1", 0);
            sock.connectToHost("127.0.0.1", server.serverPort());
        }
    }
}
