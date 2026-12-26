#include "signal-handler.h"
#include "event-tracker.h"
#include "hard-exit.h"

#include <QHash>
#include <QList>
#include <QMutex>
#include <QQmlEngine>
#include <QSocketNotifier>

#include <atomic>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>

namespace {

// Where the OS handler writes a signal: the pipe of the engine that has it.
// Plain ints in static storage, all a signal handler may touch.
std::atomic<int> g_pipeOf[NSIG];
static_assert(std::atomic<int>::is_always_lock_free);

// Per signal the write ends of all engines that asked for it, oldest first.
QMutex                 g_takersMutex;
QHash<int, QList<int>> g_takers;

} // namespace

// -----------------------------------------------------------------------------

SignalHandler::SignalHandler(QQmlEngine& engine, EventTracker& tracker,
                             QObject* parent)
    : QObject(parent)
    , m_engine(engine)
    , m_tracker(tracker)
    , m_call(engine)
{
}

// -----------------------------------------------------------------------------

SignalHandler::~SignalHandler()
{
    // Hand back the signals first, then close the pipe they were written to.
    for (auto it = m_callbacks.cbegin(); it != m_callbacks.cend(); ++it) {
        const int signo = it.key();
        {
            QMutexLocker lock(&g_takersMutex);
            QList<int>& takers = g_takers[signo];
            takers.removeOne(m_pipefd[1]);
            if (takers.isEmpty())
                std::signal(signo, SIG_DFL);
            else
                g_pipeOf[signo] = takers.last();
        }
        m_tracker.release();
    }
    delete m_notifier;
    if (m_pipefd[0] >= 0)
        ::close(m_pipefd[0]);
    if (m_pipefd[1] >= 0)
        ::close(m_pipefd[1]);
}

// -----------------------------------------------------------------------------

void SignalHandler::registerCallback(const QString& name, QJSValue callback)
{
    if (!callback.isCallable()) {
        m_engine.throwError(QJSValue::TypeError,
                            QStringLiteral("onSignal: callback is not callable"));
        return;
    }

    int signo = -1;
    if (name == QStringLiteral("SIGTERM"))
        signo = SIGTERM;
    else if (name == QStringLiteral("SIGINT"))
        signo = SIGINT;
    else if (name == QStringLiteral("SIGHUP"))
        signo = SIGHUP;
    else if (name == QStringLiteral("SIGUSR1"))
        signo = SIGUSR1;
    else if (name == QStringLiteral("SIGUSR2"))
        signo = SIGUSR2;
    else {
        m_engine.throwError(QJSValue::RangeError,
                            QStringLiteral("onSignal: unsupported signal '%1'").arg(name));
        return;
    }

    // Without the pipe a caught signal would go nowhere: the process could not
    // be stopped with SIGTERM any more. Leave the signal alone then.
    if (!ensurePipeReady()) {
        m_engine.throwError(QStringLiteral("onSignal: cannot create a pipe: %1")
                                .arg(QString::fromLocal8Bit(std::strerror(errno))));
        return;
    }

    // If replacing an existing callback for this signal, don't double-retain
    // and don't re-install the OS handler.
    if (!m_callbacks.contains(signo)) {
        m_tracker.retain();
        QMutexLocker lock(&g_takersMutex);
        g_takers[signo].append(m_pipefd[1]);
        g_pipeOf[signo] = m_pipefd[1];
        std::signal(signo, signalHandler);
    }
    m_callbacks.insert(signo, callback);
}

// -----------------------------------------------------------------------------

bool SignalHandler::ensurePipeReady()
{
    if (m_notifier)
        return true;
    // Non-blocking: a signal handler must never wait for the reader. Closed on
    // exec: a child process must not hold it.
    if (::pipe2(m_pipefd, O_CLOEXEC | O_NONBLOCK) != 0)
        return false;

    m_notifier = new QSocketNotifier(m_pipefd[0], QSocketNotifier::Read, this);
    connect(m_notifier, &QSocketNotifier::activated,
            this, &SignalHandler::onPipeActivated);
    // OS signal handlers are installed per-signal in registerCallback.
    return true;
}

// -----------------------------------------------------------------------------

void SignalHandler::onPipeActivated()
{
    char buf[32];
    ssize_t n = ::read(m_pipefd[0], buf, sizeof(buf));
    for (ssize_t i = 0; i < n; ++i) {
        int signo = static_cast<unsigned char>(buf[i]);
        auto it = m_callbacks.find(signo);
        if (it != m_callbacks.end()) {
            const JsOutcome result = m_call(it.value());
            if (result.threw && qorejs::hardExitCode(result.value) < 0) {
                qWarning("Uncaught exception in signal handler: %s",
                         qPrintable(result.summary()));
            }
        }
    }
}

// -----------------------------------------------------------------------------

void SignalHandler::signalHandler(int signo)
{
    // The code this interrupted may be about to read errno.
    const int saved = errno;
    const char c = static_cast<char>(signo);
    [[maybe_unused]] const ssize_t n = ::write(g_pipeOf[signo], &c, 1);
    errno = saved;
}

// -----------------------------------------------------------------------------

void installSignalHandler(QQmlEngine& engine, EventTracker& tracker)
{
    auto* handler = new SignalHandler(engine, tracker, &engine);
    QJSValue handlerJs = engine.newQObject(static_cast<QObject*>(handler));
    auto global = engine.globalObject();

    QJSValue factory = engine.evaluate(QStringLiteral(
        "(function(h){"
        "  return function onSignal(name, fn){ h.registerCallback(name, fn); };"
        "})"
    ));
    QJSValue onSignal = factory.call({ handlerJs });
    global.setProperty(QStringLiteral("onSignal"), onSignal);
}
