#include "js-tcp-server.h"
#include "js-tcp-socket.h"
#include "event-tracker.h"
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
    if (m_retained)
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
    if (m_retained)
        releaseTracker();
}

// -----------------------------------------------------------------------------

bool JsTcpServer::isListening() const
{
    return QTcpServer::isListening();
}

// -----------------------------------------------------------------------------

int JsTcpServer::serverPort() const
{
    return QTcpServer::serverPort();
}

// -----------------------------------------------------------------------------

QString JsTcpServer::serverAddress() const
{
    return QTcpServer::serverAddress().toString();
}

// -----------------------------------------------------------------------------

bool JsTcpServer::hasPendingConnections() const
{
    return QTcpServer::hasPendingConnections();
}

// -----------------------------------------------------------------------------

int JsTcpServer::maxPendingConnections() const
{
    return QTcpServer::maxPendingConnections();
}

// -----------------------------------------------------------------------------

void JsTcpServer::setMaxPendingConnections(int n)
{
    QTcpServer::setMaxPendingConnections(n);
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
    // pinned while the connection is up (see gc-pin.h).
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

// -----------------------------------------------------------------------------

void JsTcpServer::retainTracker()
{
    if (!m_retained && s_tracker) {
        s_tracker->retain();
        m_retained = true;
    }
    m_gcPin.pin(this);
}

// -----------------------------------------------------------------------------

void JsTcpServer::releaseTracker()
{
    if (m_retained && s_tracker) {
        s_tracker->release();
        m_retained = false;
    }
    m_gcPin.unpin(this);
}
