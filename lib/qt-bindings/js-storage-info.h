#pragma once

#include <QList>
#include <QObject>
#include <QStorageInfo>

#include "js-args.h"

// JS-facing wrapper for QStorageInfo. QStorageInfo is a value type, so this
// wrapper holds a QStorageInfo member and forwards all calls.
//
// QStorageInfo::mountedVolumes() returns QList<QStorageInfo> — V4 can't
// auto-marshall that. Instead: call mountedVolumesCount() to refresh the
// internal cache and get the count, then mountedVolume(i) to get each entry
// as a JsStorageInfo* (V4 takes ownership of the returned object).
class JsStorageInfo : public QObject {
    Q_OBJECT

public:
    Q_INVOKABLE JsStorageInfo() : QObject(nullptr) {}
    Q_INVOKABLE explicit JsStorageInfo(const QString& path)
        : QObject(nullptr), m_si(path) {}

    // Factory constructors (used internally; not Q_INVOKABLE — V4 won't call them)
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

    // Index API for the mounted-volumes list.  Call mountedVolumesCount()
    // first (refreshes the cache), then mountedVolume(i) for each entry.
    Q_INVOKABLE int          mountedVolumesCount();
    Q_INVOKABLE JsStorageInfo* mountedVolume(int i);
    Q_INVOKABLE JsStorageInfo* root();

private:
    QStorageInfo m_si;
    QList<QStorageInfo> m_cachedVolumes;
};
