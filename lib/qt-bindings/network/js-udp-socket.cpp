#include "js-udp-socket.h"
#include "event-tracker.h"

#include <QHostAddress>

// -----------------------------------------------------------------------------

thread_local EventTracker* JsUdpSocket::s_tracker = nullptr;

// -----------------------------------------------------------------------------

JsUdpSocket::JsUdpSocket()
    : QUdpSocket() {}

// -----------------------------------------------------------------------------

JsUdpSocket::~JsUdpSocket()
{
    if (m_retained)
        releaseTracker();
}

// -----------------------------------------------------------------------------

bool JsUdpSocket::bind(int port, int mode)
{
    retainTracker();
    return QUdpSocket::bind(quint16(port),
                            QAbstractSocket::BindMode(mode));
}

// -----------------------------------------------------------------------------

bool JsUdpSocket::bindAddress(const QString& address, int port, int mode)
{
    retainTracker();
    return QUdpSocket::bind(QHostAddress(address), quint16(port),
                            QAbstractSocket::BindMode(mode));
}

// -----------------------------------------------------------------------------

qint64 JsUdpSocket::writeDatagram(const QByteArray& data,
                                  const QString& host, int port)
{
    return QUdpSocket::writeDatagram(data, QHostAddress(host), quint16(port));
}

// -----------------------------------------------------------------------------

QByteArray JsUdpSocket::readDatagram()
{
    QByteArray buf(pendingDatagramSize(), Qt::Uninitialized);
    QHostAddress sender;
    quint16 senderPort = 0;
    QUdpSocket::readDatagram(buf.data(), buf.size(), &sender, &senderPort);
    return buf;
}

// -----------------------------------------------------------------------------

bool JsUdpSocket::hasPendingDatagrams() const
{
    return QUdpSocket::hasPendingDatagrams();
}

// -----------------------------------------------------------------------------

qint64 JsUdpSocket::pendingDatagramSize() const
{
    return QUdpSocket::pendingDatagramSize();
}

// -----------------------------------------------------------------------------

void JsUdpSocket::retainTracker()
{
    if (!m_retained && s_tracker) {
        s_tracker->retain();
        m_retained = true;
    }
    m_gcPin.pin(this);
}

// -----------------------------------------------------------------------------

void JsUdpSocket::releaseTracker()
{
    if (m_retained && s_tracker) {
        s_tracker->release();
        m_retained = false;
    }
    m_gcPin.unpin(this);
}
