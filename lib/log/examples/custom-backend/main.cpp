// qorelog-custom-backend — write your own sink by subclassing
// QoreLog::LogBackend. This one keeps the warnings+ in memory (a "what went
// wrong" buffer you could dump on exit, show in a UI, or attach to a report).
//
// What it shows:
//   - emitRecord() runs on the EMITTING thread (deferred() == false), so it
//     must be thread-safe — records here also come from a worker QThread;
//   - the per-backend filter (setFilter / setDefaultLevel) is applied by
//     LogCore before emitRecord, so the backend never re-checks levels;
//   - addBackend() takes ownership — don't delete the backend yourself
//     (removeBackend() is the way to drop one).
//
//   qorelog-custom-backend   → exit 0 iff exactly the expected records landed
#include <qorelog/log-backend.h>
#include <qorelog/log-core.h>

#include <QCoreApplication>
#include <QLoggingCategory>
#include <QMutex>
#include <QMutexLocker>
#include <QStringList>
#include <QThread>

#include <cstdio>

Q_LOGGING_CATEGORY(lcNet, "net")
Q_LOGGING_CATEGORY(lcDb, "db")

class MemoryBackend : public QoreLog::LogBackend {
public:
    using LogBackend::LogBackend;

    void emitRecord(const QoreLog::LogRecord& r) override
    {
        const QString line = QStringLiteral("[%1] %2: %3")
                                 .arg(QoreLog::logLevelLabel(r.type), r.category, r.msg);
        QMutexLocker lock(&m_mutex);
        m_lines.append(line);
    }

    QStringList lines() const
    {
        QMutexLocker lock(&m_mutex);
        return m_lines;
    }

private:
    mutable QMutex m_mutex;
    QStringList m_lines;
};

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);

    QoreLog::LogCore::installOnce();
    auto* core = QoreLog::LogCore::instance();

    auto* mem = new MemoryBackend;
    mem->setDefaultLevel(QtWarningMsg);   // warnings+ everywhere ...
    mem->setFilter("db", QtInfoMsg);      // ... but db from info up
    core->addBackend(mem);                // core owns it from here

    qCDebug(lcNet) << "dial";             // below both filters: dropped
    qCInfo(lcNet) << "link up";           // net wants wrn+: dropped
    qCInfo(lcDb) << "pool ready";         // db wants inf+: kept
    qCWarning(lcNet) << "link flapping";  // kept

    // A worker thread logging: emitRecord runs right there, on that thread.
    QThread* worker = QThread::create([] { qCCritical(lcDb) << "replica lost"; });
    worker->start();
    worker->wait();
    delete worker;

    const QStringList got = mem->lines();
    for (const QString& l : got)
        std::printf("%s\n", qPrintable(l));

    const QStringList want = {
        QStringLiteral("[inf] db: pool ready"),
        QStringLiteral("[wrn] net: link flapping"),
        QStringLiteral("[err] db: replica lost"),
    };
    return got == want ? 0 : 1;
}
