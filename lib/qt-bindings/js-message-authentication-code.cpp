#include "js-message-authentication-code.h"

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
    if (!JsCryptographicHash::check(this, m_algo))
        return;
    if (const auto bytes = bytesArg(this, data))
        m_mac.addData(*bytes);
}

// -----------------------------------------------------------------------------

QByteArray JsMessageAuthenticationCode::result() const
{
    if (!JsCryptographicHash::check(this, m_algo))
        return QByteArray();
    if (m_haveKey)
        return m_mac.result();
    throwFor(this, QJSValue::TypeError, QStringLiteral("QMessageAuthenticationCode has no key"));
    return QByteArray();
}
