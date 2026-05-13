#pragma once

#include <QFileInfo>
#include <QObject>
#include <QString>

// JS-facing wrapper for QFileInfo. QFileInfo is a value type, so this
// wrapper holds a QFileInfo member and forwards all calls.
class JsFileInfo : public QObject {
    Q_OBJECT
    QFileInfo m_fi;
public:
    Q_INVOKABLE JsFileInfo() : QObject(nullptr) {}
    Q_INVOKABLE explicit JsFileInfo(const QString& path) : QObject(nullptr), m_fi(path) {}

    Q_INVOKABLE void setFile(const QString& path) { m_fi.setFile(path); }

    Q_INVOKABLE QString path() const              { return m_fi.path(); }
    Q_INVOKABLE QString absolutePath() const      { return m_fi.absolutePath(); }
    Q_INVOKABLE QString absoluteFilePath() const  { return m_fi.absoluteFilePath(); }
    Q_INVOKABLE QString canonicalFilePath() const { return m_fi.canonicalFilePath(); }
    Q_INVOKABLE QString fileName() const          { return m_fi.fileName(); }
    Q_INVOKABLE QString baseName() const          { return m_fi.baseName(); }
    Q_INVOKABLE QString completeSuffix() const    { return m_fi.completeSuffix(); }
    Q_INVOKABLE QString suffix() const            { return m_fi.suffix(); }

    Q_INVOKABLE bool exists() const       { return m_fi.exists(); }
    Q_INVOKABLE bool isFile() const       { return m_fi.isFile(); }
    Q_INVOKABLE bool isDir() const        { return m_fi.isDir(); }
    Q_INVOKABLE bool isSymLink() const    { return m_fi.isSymLink(); }
    Q_INVOKABLE bool isHidden() const     { return m_fi.isHidden(); }
    Q_INVOKABLE bool isReadable() const   { return m_fi.isReadable(); }
    Q_INVOKABLE bool isWritable() const   { return m_fi.isWritable(); }
    Q_INVOKABLE bool isExecutable() const { return m_fi.isExecutable(); }
    Q_INVOKABLE bool isAbsolute() const   { return m_fi.isAbsolute(); }
    Q_INVOKABLE bool isRelative() const   { return m_fi.isRelative(); }

    Q_INVOKABLE qint64 size() const { return m_fi.size(); }
};
