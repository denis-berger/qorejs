#pragma once

#include <QFile>
#include <QMutex>
#include <QString>

#include <qorelog/log-backend.h>

namespace QoreLog {

// Appends one line per record:
//   [HH:mm:ss.zzz] [INF] [net] connected to hostA  @ net.qml:42
// (`@ file:line` only when the record has a location). Writes are serialized
// and flushed per record — crash durability over throughput.
class FileBackend : public LogBackend {
public:
    explicit FileBackend(const QString& path, QObject* parent = nullptr);

    void emitRecord(const LogRecord& r) override;

private:
    QFile m_file;
    QMutex m_writeMutex;
};

} // namespace QoreLog
