#pragma once

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QObject>
#include <QString>

// JS-facing wrapper for QFileInfo. QFileInfo is a value type, so this
// wrapper holds a QFileInfo member and forwards all calls.
//
// Timestamp getters return QDateTime; V4 marshals that to a JS `Date`
// automatically (a value-type registered with the meta system).
class JsFileInfo : public QObject {
    Q_OBJECT

public:
    Q_INVOKABLE JsFileInfo() : QObject(nullptr) {}
    Q_INVOKABLE explicit JsFileInfo(const QString& path) : QObject(nullptr), m_fi(path) {}

    Q_INVOKABLE void setFile(const QString& path) { m_fi.setFile(path); }
    // What was read once stays until refresh(), unless setCaching(false).
    Q_INVOKABLE void refresh()                    { m_fi.refresh(); }
    Q_INVOKABLE bool caching() const              { return m_fi.caching(); }
    Q_INVOKABLE void setCaching(bool on)          { m_fi.setCaching(on); }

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

    // Timestamps — V4 returns each as a JS Date.
    Q_INVOKABLE QDateTime lastModified() const { return m_fi.lastModified(); }
    Q_INVOKABLE QDateTime lastRead() const     { return m_fi.lastRead(); }
    Q_INVOKABLE QDateTime birthTime() const    { return m_fi.birthTime(); }

    // Symlink target. Empty string if !isSymLink().
    Q_INVOKABLE QString symLinkTarget() const  { return m_fi.symLinkTarget(); }

    // Ownership.
    Q_INVOKABLE QString owner() const { return m_fi.owner(); }
    Q_INVOKABLE QString group() const { return m_fi.group(); }
    Q_INVOKABLE uint    ownerId() const { return m_fi.ownerId(); }
    Q_INVOKABLE uint    groupId() const { return m_fi.groupId(); }

    // Permission bits — int matches QFile::Permissions QFlag layout.
    Q_INVOKABLE int permissions() const { return int(m_fi.permissions()); }

private:
    QFileInfo m_fi;
};
