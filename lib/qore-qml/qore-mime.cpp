#include "qore-mime.h"

#include "js-bytes.h"

#include <QMimeType>

namespace {

QVariantMap toMap(const QMimeType& mt)
{
    return {
        { QStringLiteral("name"),            mt.name() },
        { QStringLiteral("comment"),         mt.comment() },
        { QStringLiteral("genericIconName"), mt.genericIconName() },
        { QStringLiteral("iconName"),        mt.iconName() },
        { QStringLiteral("suffixes"),        mt.suffixes() },
        { QStringLiteral("preferredSuffix"), mt.preferredSuffix() },
        { QStringLiteral("parentMimeTypes"), mt.parentMimeTypes() },
        { QStringLiteral("valid"),           mt.isValid() },
    };
}

} // namespace

QVariantMap QoreMime::mimeTypeForFile(const QString& path) const
{
    return toMap(m_db.mimeTypeForFile(path));
}

QVariantMap QoreMime::mimeTypeForName(const QString& name) const
{
    return toMap(m_db.mimeTypeForName(name));
}

QVariantMap QoreMime::mimeTypeForData(const QJSValue& data) const
{
    const auto bytes = bytesArg(this, data);
    return bytes ? toMap(m_db.mimeTypeForData(*bytes)) : QVariantMap();
}

QString QoreMime::suffixForType(const QString& name) const
{
    return m_db.mimeTypeForName(name).preferredSuffix();
}
