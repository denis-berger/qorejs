#include "js-rtt-channel.h"

#include "js-rtt-session.h"

#include <QJSValue>
#include <QQmlEngine>

JsRttChannel::JsRttChannel(int up, int down, JsRttSession* session)
    : QObject(session)
    , m_session(session)
    , m_up(up)
    , m_down(down)
{
    // Never JS-constructed, so its lifetime is the session's. The session's own
    // GcPin keeps the parent alive while open, which is what makes a JS closure
    // holding ONLY a channel safe.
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

    // Walk back over at most 3 continuation bytes (10xxxxxx) to find the lead
    // byte of a possibly-incomplete final sequence. A UTF-8 sequence is at most
    // 4 bytes, so anything further back is necessarily complete.
    int i = n - 1;
    int continuations = 0;
    while (i >= 0 && (static_cast<quint8>(buf[i]) & 0xC0) == 0x80 && continuations < 3) {
        --i;
        ++continuations;
    }
    if (i < 0)
        return n;   // all continuations, no lead: malformed — let the decoder deal

    const quint8 lead = static_cast<quint8>(buf[i]);
    int expected;
    if ((lead & 0x80) == 0x00)      expected = 1;   // 0xxxxxxx
    else if ((lead & 0xE0) == 0xC0) expected = 2;   // 110xxxxx
    else if ((lead & 0xF0) == 0xE0) expected = 3;   // 1110xxxx
    else if ((lead & 0xF8) == 0xF0) expected = 4;   // 11110xxx
    else                            return n;       // not a lead byte: malformed

    const int available = n - i;
    // Complete (or over-long, i.e. malformed) — nothing to withhold.
    return available >= expected ? n : i;
}

void JsRttChannel::feed(const QByteArray& raw)
{
    if (raw.isEmpty())
        return;

    // Raw first, byte-exact and unbuffered — the contract is "as read".
    if (isSignalConnected(m_dataSig))
        emit dataReceived(raw);

    if (!isSignalConnected(m_textSig)) {
        // Nobody wants text; don't accumulate a buffer that will never drain.
        m_pending.clear();
        return;
    }

    m_pending += raw;
    int cut = completeUtf8Prefix(m_pending);

    // A partial sequence can never exceed 3 held-back bytes. More than that
    // means the stream is not UTF-8 (or is corrupt), and withholding would wedge
    // the channel forever — flush instead and let the decoder substitute.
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

    // ArrayBuffer (and anything else V4 converts to QByteArray).
    const QVariant v = data.toVariant();
    if (v.typeId() == QMetaType::QByteArray)
        return writeBytes(v.toByteArray());

    if (m_session)
        m_session->reportWarning(
            QStringLiteral("channel %1: write() expects a string or an ArrayBuffer")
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
