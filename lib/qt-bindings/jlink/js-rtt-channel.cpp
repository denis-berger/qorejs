#include "js-rtt-channel.h"

#include "js-args.h"
#include "js-rtt-session.h"

#include <QJSValue>
#include <QQmlEngine>

JsRttChannel::JsRttChannel(int up, int down, JsRttSession* session)
    : QObject(session)
    , m_session(session)
    , m_up(up)
    , m_down(down)
{
    // The session's, which pins itself while it is open: a script may keep a channel only.
    QQmlEngine::setObjectOwnership(this, QQmlEngine::CppOwnership);

    const QMetaObject* mo = metaObject();
    m_dataSig = mo->method(mo->indexOfSignal("dataReceived(QByteArray)"));
    m_textSig = mo->method(mo->indexOfSignal("textReceived(QString)"));
}

void JsRttChannel::setDown(int down)
{
    if (down == m_down)
        return;
    m_down = down;
    emit downChanged();
}

void JsRttChannel::setName(const QString& n)
{
    if (n == m_name)
        return;
    m_name = n;
    emit nameChanged();
}

int JsRttChannel::completeUtf8Prefix(const QByteArray& buf)
{
    const int n = buf.size();
    if (n == 0)
        return 0;

    // Back over the continuation bytes (10xxxxxx, 3 at most) to the first byte of the last sequence.
    int i = n - 1;
    int continuations = 0;
    while (i >= 0 && (static_cast<quint8>(buf[i]) & 0xC0) == 0x80 && continuations < 3) {
        --i;
        ++continuations;
    }
    if (i < 0)
        return n;   // malformed: for the decoder to deal with

    const quint8 lead = static_cast<quint8>(buf[i]);
    int expected;
    if ((lead & 0x80) == 0x00)      expected = 1;   // 0xxxxxxx
    else if ((lead & 0xE0) == 0xC0) expected = 2;   // 110xxxxx
    else if ((lead & 0xF0) == 0xE0) expected = 3;   // 1110xxxx
    else if ((lead & 0xF8) == 0xF0) expected = 4;   // 11110xxx
    else                            return n;       // not a lead byte: malformed

    const int available = n - i;
    return available >= expected ? n : i;
}

void JsRttChannel::feed(const QByteArray& raw)
{
    if (raw.isEmpty())
        return;

    if (isSignalConnected(m_dataSig))
        emit dataReceived(raw);

    if (!isSignalConnected(m_textSig)) {
        // Else it would never drain.
        m_pending.clear();
        return;
    }

    m_pending += raw;
    int cut = completeUtf8Prefix(m_pending);

    // More than 3 bytes are no part of a character: this is not UTF-8, and waiting would never end.
    if (m_pending.size() - cut > 3)
        cut = m_pending.size();

    if (cut == 0)
        return;

    const QString text = QString::fromUtf8(m_pending.constData(), cut);
    m_pending.remove(0, cut);
    if (!text.isEmpty())
        emit textReceived(text);
}

qint64 JsRttChannel::writeBytes(const QByteArray& bytes)
{
    if (!m_session)
        return -1;
    return m_session->writeToChannel(this, bytes);
}

qint64 JsRttChannel::write(const QJSValue& data)
{
    if (data.isString())
        return writeBytes(data.toString().toUtf8());

    if (const auto bytes = bytesOf(data))
        return writeBytes(*bytes);

    if (m_session)
        m_session->reportWarning(
            QStringLiteral("channel %1: write() expects a string, an ArrayBuffer or a typed array")
                .arg(m_up));
    return -1;
}

qint64 JsRttChannel::writeLine(const QString& text)
{
    const QByteArray eol =
        m_session ? m_session->lineEnding().toUtf8() : QByteArrayLiteral("\n");
    QByteArray bytes = text.toUtf8();
    if (!bytes.endsWith(eol))
        bytes += eol;
    return writeBytes(bytes);
}
