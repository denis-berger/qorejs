#include "js-message-authentication-code.h"

#include "js-args.h"

#include <QQmlEngine>

// -----------------------------------------------------------------------------

void JsMessageAuthenticationCode::setKey(const QJSValue& key)
{
    // From the constructor this can only warn; result() throws then.
    const auto bytes = bytesArg(this, key);
    m_haveKey = bytes.has_value();
    if (bytes)
        m_mac.setKey(*bytes);
}

// -----------------------------------------------------------------------------

void JsMessageAuthenticationCode::addData(const QJSValue& data)
{
    if (const auto bytes = bytesArg(this, data))
        m_mac.addData(*bytes);
}

// -----------------------------------------------------------------------------

QByteArray JsMessageAuthenticationCode::result() const
{
    if (m_haveKey)
        return m_mac.result();
    if (QQmlEngine* engine = engineOf(this))
        engine->throwError(QJSValue::TypeError,
                           QStringLiteral("QMessageAuthenticationCode has no key"));
    return QByteArray();
}
