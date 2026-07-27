#include "js-serial-port.h"
#include "event-tracker.h"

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
    if (ok)
        retainTracker();
    return ok;
}

void JsSerialPort::close()
{
    QSerialPort::close();
    if (m_retained)
        releaseTracker();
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
