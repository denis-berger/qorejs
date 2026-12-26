#pragma once

#include <QFile>
#include <QMutex>
#include <QString>

#include <qorelog/log-backend.h>

namespace QoreLog {

// Appends each record as logRecordToLine(). Writes are serialized and unbuffered:
// crash durability over throughput. When a write fails (disk full) the record is
// lost; that is reported once, until a write works again.
class FileBackend : public LogBackend {
public:
    explicit FileBackend(const QString& path, QObject* parent = nullptr);

    void emitRecord(const LogRecord& r) override;

private:
    void write(const QString& line);

    QFile m_file;
    QMutex m_writeMutex;
    bool m_failed = false;
};

} // namespace QoreLog
