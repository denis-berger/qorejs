#include "js-tcp-socket.h"
#include "event-tracker.h"

// -----------------------------------------------------------------------------

thread_local EventTracker* JsTcpSocket::s_tracker = nullptr;

// -----------------------------------------------------------------------------

JsTcpSocket::JsTcpSocket()
    : QTcpSocket()
{
    connect(this, &QAbstractSocket::disconnected,
            this, &JsTcpSocket::onDisconnected);
}

// -----------------------------------------------------------------------------

JsTcpSocket::~JsTcpSocket()
{
    // A connected socket still emits disconnected() from the base destructor.
    disconnect(this, &QAbstractSocket::disconnected, this, &JsTcpSocket::onDisconnected);
    if (m_retained)
        releaseTracker();
}

// -----------------------------------------------------------------------------

void JsTcpSocket::connectToHost(const QString& host, int port)
{
    retainTracker();
    QTcpSocket::connectToHost(host, quint16(port));
}

// -----------------------------------------------------------------------------

void JsTcpSocket::connectToHost(const QString& host, int port, int openMode)
{
    retainTracker();
    QTcpSocket::connectToHost(host, quint16(port), QIODevice::OpenMode(openMode));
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

void JsTcpSocket::onDisconnected()
{
    if (m_retained)
        releaseTracker();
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
