// qorelog-consumer — a Qt Core-only app using QoreLog with no QML and no
// qorejs: plain qC* emission, a file backend with a per-category filter.
//   qorelog-consumer <logfile>   → exit 0 iff the filter let exactly the
//                                  warning through
#include <qorelog/file-backend.h>
#include <qorelog/log-core.h>

#include <QCoreApplication>
#include <QFile>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcNet, "net")

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    if (argc < 2)
        return 2;
    const QString path = QString::fromLocal8Bit(argv[1]);

    QoreLog::LogCore::installOnce();
    auto* core = QoreLog::LogCore::instance();
    auto* fb = core->fileBackend(path);
    fb->setFilter(QStringLiteral("net"), QtWarningMsg);
    core->addBackend(fb);

    qCInfo(lcNet) << "link up";             // below the backend's minimum
    qCWarning(lcNet) << "link flapping";    // passes
    qCInfo(core->category(QStringLiteral("db"))) << "runtime category";

    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return 1;
    const QByteArray text = f.readAll();
    const bool ok = text.contains("link flapping") && !text.contains("link up")
                    && text.contains("runtime category");
    return ok ? 0 : 1;
}
