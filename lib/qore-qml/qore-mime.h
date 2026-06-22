#pragma once

#include <QMimeDatabase>
#include <QObject>
#include <QString>
#include <QVariantMap>
#include <QtQmlIntegration>

// `Mime` — host-portable MIME-type detection. Replaces Python `mimetypes` and
// Node `mime`. Wraps QtCore's QMimeDatabase (no extra module dependency). All
// lookups return a plain JS object (QVariantMap auto-converts):
//
//   { name, comment, genericIconName, iconName, suffixes[],
//     preferredSuffix, parentMimeTypes[], valid }
//
// An unknown/invalid type still returns the object with `valid:false` (Qt maps
// it to "application/octet-stream") rather than throwing. Pure QtCore — loads
// in any QML host via `import Qore`.
class QoreMime : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Mime)
    QML_SINGLETON

public:
    explicit QoreMime(QObject* parent = nullptr) : QObject(parent) {}

    // Sniff by content + filename (best guess; opens the file if present).
    Q_INVOKABLE QVariantMap mimeTypeForFile(const QString& path) const;

    // Look up a MIME type by its canonical name, e.g. "text/plain".
    Q_INVOKABLE QVariantMap mimeTypeForName(const QString& name) const;

    // Sniff from in-memory bytes (ArrayBuffer / QByteArray auto-converts).
    Q_INVOKABLE QVariantMap mimeTypeForData(const QByteArray& data) const;

    // Convenience: preferred file suffix for a MIME name (empty if unknown).
    Q_INVOKABLE QString suffixForType(const QString& name) const;

private:
    QMimeDatabase m_db;
};
