#include "js-serial-port.h"
#include "event-tracker.h"

#include <QPointer>
#include <QSocketNotifier>

#include <poll.h>
#include <sys/ioctl.h>

// In a non-qorejs QML host (qoreml, qml), the `qorejs_register_module`
// entrypoint is never called, so s_tracker stays null and retain/release are
// no-ops — correct, since those hosts have no auto-quit. Only the qorejs
// require('qore:serial') / global path wires the tracker.
thread_local EventTracker* JsSerialPort::s_tracker = nullptr;

// -----------------------------------------------------------------------------

JsSerialPort::JsSerialPort()
    : QSerialPort()
{
}

JsSerialPort::JsSerialPort(const QString& portName)
    : QSerialPort(portName)
{
}

JsSerialPort::~JsSerialPort()
{
    if (m_retained)
        releaseTracker();
}

// -----------------------------------------------------------------------------

bool JsSerialPort::open(int mode)
{
    const bool ok = QSerialPort::open(QIODevice::OpenMode(mode));
    if (!ok)
        return false;
    m_lost = false;
    m_hangup = new QSocketNotifier(QSerialPort::handle(), QSocketNotifier::Exception, this);
    connect(m_hangup, &QSocketNotifier::activated, this, &JsSerialPort::checkHangup);
    retainTracker();
    return true;
}

void JsSerialPort::close()
{
    if (m_hangup) {
        m_hangup->setEnabled(false);
        m_hangup->deleteLater();
        m_hangup = nullptr;
    }
    QSerialPort::close();
    if (m_retained)
        releaseTracker();
}

// -----------------------------------------------------------------------------

void JsSerialPort::checkHangup()
{
    const int fd = int(QSerialPort::handle());
    pollfd line{ fd, 0, 0 };
    if (::poll(&line, 1, 0) < 1 || !(line.revents & (POLLHUP | POLLERR | POLLNVAL)))
        return;
    int waiting = 0;
    if (::ioctl(fd, FIONREAD, &waiting) == 0 && waiting > 0)
        return;                 // Qt reads that first, and this comes again

    m_lost = true;
    m_hangup->setEnabled(false);
    setErrorString(QStringLiteral("Device disappeared from the system"));
    const QPointer<JsSerialPort> self = this;
    emit errorOccurred(QSerialPort::ResourceError);
    if (self && m_lost)         // the handler may have opened it again
        close();
}

// -----------------------------------------------------------------------------

void JsSerialPort::retainTracker()
{
    if (!m_retained && s_tracker) {
        s_tracker->retain();
        m_retained = true;
    }
    m_gcPin.pin(this);
}

void JsSerialPort::releaseTracker()
{
    if (m_retained && s_tracker) {
        s_tracker->release();
        m_retained = false;
    }
    m_gcPin.unpin(this);
}
