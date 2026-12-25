#include "js-tcp-socket.h"
#include "event-tracker.h"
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
    if (m_retained)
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

void JsTcpSocket::disconnectFromHost()
{
    QTcpSocket::disconnectFromHost();
}

// -----------------------------------------------------------------------------

bool JsTcpSocket::waitForConnected(int msecs)
{
    return QTcpSocket::waitForConnected(msecs);
}

// -----------------------------------------------------------------------------

bool JsTcpSocket::waitForReadyRead(int msecs)
{
    return QTcpSocket::waitForReadyRead(msecs);
}

// -----------------------------------------------------------------------------

bool JsTcpSocket::waitForDisconnected(int msecs)
{
    return QTcpSocket::waitForDisconnected(msecs);
}

// -----------------------------------------------------------------------------

bool JsTcpSocket::waitForBytesWritten(int msecs)
{
    return QTcpSocket::waitForBytesWritten(msecs);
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

// -----------------------------------------------------------------------------

void JsTcpSocket::retainTracker()
{
    if (!m_retained && s_tracker) {
        s_tracker->retain();
        m_retained = true;
    }
    m_gcPin.pin(this);
}

// -----------------------------------------------------------------------------

void JsTcpSocket::releaseTracker()
{
    if (m_retained && s_tracker) {
        s_tracker->release();
        m_retained = false;
    }
    m_gcPin.unpin(this);
}
