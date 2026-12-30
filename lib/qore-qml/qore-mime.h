#pragma once

#include <QJSValue>
#include <QMimeDatabase>
#include <QObject>
#include <QString>
#include <QVariantMap>
#include <QtQmlIntegration>

// `Mime`: MIME types from QMimeDatabase, as { name, comment, genericIconName, iconName, suffixes,
// preferredSuffix, parentMimeTypes, valid }. A name it does not know has `valid: false`, a file or data
// it does not know is "application/octet-stream".
class QoreMime : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Mime)
    QML_SINGLETON

public:
    explicit QoreMime(QObject* parent = nullptr) : QObject(parent) {}

    // By content and name; opens the file if it is there.
    Q_INVOKABLE QVariantMap mimeTypeForFile(const QString& path) const;
    Q_INVOKABLE QVariantMap mimeTypeForName(const QString& name) const;

    // Of bytes or text.
    Q_INVOKABLE QVariantMap mimeTypeForData(const QJSValue& data) const;

    // The suffix without the dot, empty for an unknown name.
    Q_INVOKABLE QString suffixForType(const QString& name) const;

private:
    QMimeDatabase m_db;
};
