#include "js-text-stream.h"

#include "js-args.h"

#include <QQmlEngine>

// -----------------------------------------------------------------------------

JsTextStream::JsTextStream(const QJSValue& device)
{
    auto* io = qobject_cast<QIODevice*>(device.toQObject());
    if (!io) {
        // A constructor cannot throw: the object has no engine yet.
        qWarning("QTextStream: the argument is not a device");
        return;
    }
    m_device = device;
    m_ts.setDevice(io);
    connect(io, &QObject::destroyed, this, [this] {
        // What was written since it closed goes nowhere. With this status setDevice()
        // does not try to flush it into what is left of the device.
        m_ts.setStatus(QTextStream::WriteFailed);
        m_ts.setDevice(nullptr);
        m_device = QJSValue();
    });
}

// -----------------------------------------------------------------------------

void JsTextStream::setEncoding(int enc)
{
    if (enc < 0 || enc > QStringConverter::LastEncoding) {   // Qt indexes a table with it
        if (QQmlEngine* engine = engineOf(this))
            engine->throwError(QJSValue::RangeError,
                               QStringLiteral("unknown encoding: %1").arg(enc));
        return;
    }
    m_ts.setEncoding(QStringConverter::Encoding(enc));
}
