#include "js-tcp-server.h"
#include "js-tcp-socket.h"
#include "js-args.h"

#include <QHostAddress>
#include <QQmlEngine>

// -----------------------------------------------------------------------------

thread_local EventTracker* JsTcpServer::s_tracker = nullptr;

// -----------------------------------------------------------------------------

JsTcpServer::JsTcpServer()
    : QTcpServer() {}

// -----------------------------------------------------------------------------

JsTcpServer::~JsTcpServer()
{
    releaseTracker();
}

// -----------------------------------------------------------------------------

bool JsTcpServer::listen(const QString& host, int port)
{
    const auto p = portArg(this, port);
    if (!p)
        return false;
    QHostAddress addr = host.isEmpty() ? QHostAddress::Any : QHostAddress(host);
    bool ok = QTcpServer::listen(addr, *p);
    if (ok)
        retainTracker();
    return ok;
}

// -----------------------------------------------------------------------------

void JsTcpServer::close()
{
    QTcpServer::close();
    releaseTracker();
}

// -----------------------------------------------------------------------------

QTcpSocket* JsTcpServer::nextPendingConnection()
{
    QTcpSocket* next = QTcpServer::nextPendingConnection();
    auto* sock = qobject_cast<JsTcpSocket*>(next);
    if (!sock)
        return next;
    sock->setParent(nullptr);
    // Wrapped here and not by the return: only an object its engine knows can be
    // pinned while the connection is up.
    if (QQmlEngine* engine = engineOf(this))
        engine->newQObject(sock);
    sock->holdWhileConnected();
    return sock;
}

// -----------------------------------------------------------------------------

void JsTcpServer::incomingConnection(qintptr socketDescriptor)
{
    if (AcceptGuard::isScarce(socketDescriptor)) {
        m_guard.refuse(socketDescriptor);
        return;
    }
    auto* sock = new JsTcpSocket();
    sock->setParent(this);          // until the script takes it
    sock->setSocketDescriptor(socketDescriptor);
    addPendingConnection(sock);
}
