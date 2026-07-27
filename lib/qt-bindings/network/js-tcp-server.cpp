#include "js-tcp-server.h"
#include "js-tcp-socket.h"
#include "event-tracker.h"

#include <QHostAddress>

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
    QHostAddress addr = host.isEmpty() ? QHostAddress::Any : QHostAddress(host);
    bool ok = QTcpServer::listen(addr, quint16(port));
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
    return QTcpServer::nextPendingConnection();
}

// -----------------------------------------------------------------------------

void JsTcpServer::incomingConnection(qintptr socketDescriptor)
{
    auto* sock = new JsTcpSocket();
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
