#pragma once

#include <QFile>
#include <QMutex>
#include <QString>

#include <qorelog/log-backend.h>

namespace QoreLog {

// Appends each record as logRecordToLine(), unbuffered: a crash loses none. What cannot be written
// (the disk is full) is lost. That is reported once, until it works again.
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
