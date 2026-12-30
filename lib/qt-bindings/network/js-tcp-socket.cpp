#include "js-tcp-socket.h"
#include "js-args.h"

// -----------------------------------------------------------------------------

thread_local EventTracker* JsTcpSocket::s_tracker = nullptr;

// -----------------------------------------------------------------------------

JsTcpSocket::JsTcpSocket()
    : QTcpSocket()
{
    connect(this, &QAbstractSocket::stateChanged,
            this, &JsTcpSocket::onStateChanged);
}

// -----------------------------------------------------------------------------

JsTcpSocket::~JsTcpSocket()
{
    // A connected socket still changes state in the base destructor.
    disconnect(this, &QAbstractSocket::stateChanged, this, &JsTcpSocket::onStateChanged);
    releaseTracker();
}

// -----------------------------------------------------------------------------

void JsTcpSocket::connectToHost(const QString& host, int port)
{
    if (const auto p = portArg(this, port)) {
        retainTracker();
        QTcpSocket::connectToHost(host, *p);
    }
}

// -----------------------------------------------------------------------------

void JsTcpSocket::connectToHost(const QString& host, int port, int openMode)
{
    if (const auto p = portArg(this, port)) {
        retainTracker();
        QTcpSocket::connectToHost(host, *p, QIODevice::OpenMode(openMode));
    }
}

// -----------------------------------------------------------------------------

void JsTcpSocket::onStateChanged(QAbstractSocket::SocketState state)
{
    if (state == QAbstractSocket::UnconnectedState)
        releaseTracker();
}

// -----------------------------------------------------------------------------

void JsTcpSocket::holdWhileConnected()
{
    if (QAbstractSocket::state() == QAbstractSocket::ConnectedState)
        retainTracker();
}
