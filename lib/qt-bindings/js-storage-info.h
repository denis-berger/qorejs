#pragma once

#include <QList>
#include <QObject>
#include <QStorageInfo>

#include "js-args.h"

// QStorageInfo, a value type. V4 cannot take a QList of them: mountedVolumesCount() looks the volumes
// up and counts them, mountedVolume(i) gives one of these.
class JsStorageInfo : public QObject {
    Q_OBJECT

public:
    Q_INVOKABLE JsStorageInfo() : QObject(nullptr) {}
    Q_INVOKABLE explicit JsStorageInfo(const QString& path)
        : QObject(nullptr), m_si(path) {}

    explicit JsStorageInfo(const QStorageInfo& si) : QObject(nullptr), m_si(si) {}

    Q_INVOKABLE bool    isValid() const             { return m_si.isValid(); }
    Q_INVOKABLE bool    isReady() const             { return m_si.isReady(); }
    Q_INVOKABLE bool    isReadOnly() const          { return m_si.isReadOnly(); }
    Q_INVOKABLE bool    isRoot() const              { return m_si.isRoot(); }
    Q_INVOKABLE QString rootPath() const            { return m_si.rootPath(); }
    Q_INVOKABLE QByteArray device() const           { return toScript(m_si.device()); }
    Q_INVOKABLE QByteArray subvolume() const        { return toScript(m_si.subvolume()); }
    Q_INVOKABLE QByteArray fileSystemType() const   { return toScript(m_si.fileSystemType()); }
    Q_INVOKABLE QString name() const                { return m_si.name(); }
    Q_INVOKABLE QString displayName() const         { return m_si.displayName(); }
    Q_INVOKABLE qint64  bytesTotal() const          { return m_si.bytesTotal(); }
    Q_INVOKABLE qint64  bytesFree() const           { return m_si.bytesFree(); }
    Q_INVOKABLE qint64  bytesAvailable() const      { return m_si.bytesAvailable(); }
    Q_INVOKABLE int     blockSize() const           { return m_si.blockSize(); }
    Q_INVOKABLE void    refresh()                   { m_si.refresh(); }

    Q_INVOKABLE int          mountedVolumesCount();
    Q_INVOKABLE JsStorageInfo* mountedVolume(int i);
    Q_INVOKABLE JsStorageInfo* root();

private:
    QStorageInfo m_si;
    QList<QStorageInfo> m_cachedVolumes;
};
