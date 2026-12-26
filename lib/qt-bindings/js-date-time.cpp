#include "js-date-time.h"

#include "js-bytes.h"

// -----------------------------------------------------------------------------

qint64 JsDateTime::secsTo(const QJSValue& other) const
{
    if (const auto* date = qobject_cast<JsDateTime*>(other.toQObject()))
        return m_dt.secsTo(date->m_dt);
    if (other.isNumber())
        return m_dt.secsTo(QDateTime::fromSecsSinceEpoch(qint64(other.toNumber())));
    throwFor(this, QJSValue::TypeError,
             QStringLiteral("QDateTime.secsTo() takes a QDateTime or seconds since 1970"));
    return 0;
}
