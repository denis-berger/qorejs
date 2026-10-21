#pragma once

#include <QFile>
#include <QMutex>
#include <QString>

#include <qorelog/log-backend.h>

namespace QoreLog {

// FileBackend — writes each accepted record as one decorated line to a file
// (append mode). The decoration the implicit-stderr chain lacks:
//   [HH:mm:ss.zzz] [INF] [net] connected to hostA  @ net.qml:42
// (the `@ file:line` is omitted when the record carries no source location —
// JS-mode logger records have none, quirk #35). Used for embedded log
// persistence across reboots. Constructed via `Log.fileBackend(path)` (a
// factory, so the ctor is not Q_INVOKABLE and the class needs no Q_OBJECT of
// its own — it inherits LogBackend's metadata for the JS-reachable setFilter).
//
// Thread-safe: emitRecord runs on the EMITTING thread (a Worker's log reaches
// here on the worker thread), so writes are serialized by m_writeMutex. The
// file is flushed per record — log volume is low and durability (crash → logs
// survive) matters more than throughput here.
class FileBackend : public LogBackend {
public:
    explicit FileBackend(const QString& path, QObject* parent = nullptr);

    void emitRecord(const LogRecord& r) override;

private:
    QFile m_file;
    QMutex m_writeMutex;
};

} // namespace QoreLog
