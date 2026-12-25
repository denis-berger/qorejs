#pragma once

#include <QObject>
#include <QPointer>
#include <QTcpSocket>

#include <functional>
#include <utility>

class QHttpServerRequest;
class QWebSocket;

// One accepted connection, as the raw socket Qt's HTTP parser reads from. Qt 6.8
// gives no access to it, and three things need it:
//  - a limit on what a request may bring. Qt has one since 6.11; before, it
//    collects a body of any size, and no handler is asked until it is complete;
//  - word that the client left while its answer is still being written;
//  - how much of that answer still waits. Over TLS that is on this socket only.
//
// The body limit counts bytes instead of parsing HTTP a second time: what came in
// since the last request was handed to a handler belongs to the next one.
class HttpConnection : public QObject {
    Q_OBJECT
public:
    HttpConnection(QTcpSocket* socket, const qint64& maximumBodySize, QObject* parent);

    // Names a connection by its two ends, all that a request tells about it.
    static QString keyOf(const QHttpServerRequest& request);
    static QString keyOf(const QWebSocket& socket);
    QString key() const { return m_key; }

    // Called when Qt has connected its own handler: see afterQt().
    void connectLast();

    void requestArrived();      // its bytes are accounted for, the answer begins
    void answered();            // the answer is written, or handed to Qt whole
    void becameWebSocket();     // no more HTTP: the limits of QWebSocket apply

    qint64 bytesToWrite() const;
    qint64 encryptedBytesToWrite() const;
    void hangUp();              // closes, behind what is still unsent

signals:
    void bytesWritten(qint64 bytes);
    void closed();              // delivered from the event loop, never inside a write

private:
    void beforeQt();
    void afterQt();
    void refuse();

    QPointer<QTcpSocket> m_socket;
    const qint64&        m_maximumBodySize;   // the server's setting, -1 = no limit
    QString              m_key;
    qint64               m_taken   = 0;       // bytes Qt took for the current request
    qint64               m_waiting = 0;       // bytes on the socket when Qt was called
    bool                 m_answering = false;
    bool                 m_refused   = false;
    bool                 m_webSocket = false;
};

// Encrypted bytes a TLS socket still has to send, 0 for a plain one.
qint64 encryptedBacklog(const QAbstractSocket* socket);

// A TCP or TLS server that shows every connection to `accepted` before Qt's HTTP
// server gets it.
template <typename Base>
class HookedServer : public Base {
public:
    HookedServer(std::function<void(QTcpSocket*)> accepted, QObject* parent)
        : Base(parent), m_accepted(std::move(accepted)) {}

    QTcpSocket* nextPendingConnection() override
    {
        QTcpSocket* socket = Base::nextPendingConnection();
        if (socket)
            m_accepted(socket);
        return socket;
    }

private:
    std::function<void(QTcpSocket*)> m_accepted;
};
