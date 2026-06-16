#include "signal_handler.h"
#include "event_tracker.h"

#include <QQmlEngine>
#include <QSocketNotifier>

#include <csignal>
#include <unistd.h>

// -----------------------------------------------------------------------------

SignalHandler* SignalHandler::s_instance = nullptr;

// -----------------------------------------------------------------------------

SignalHandler::SignalHandler(QQmlEngine& engine, EventTracker& tracker,
                             QObject* parent)
    : QObject(parent)
    , m_engine(engine)
    , m_tracker(tracker)
{
}

// -----------------------------------------------------------------------------

SignalHandler::~SignalHandler()
{
    if (m_notifier) {
        m_notifier->setEnabled(false);
        delete m_notifier;
    }
    if (m_pipefd[0] >= 0)
        ::close(m_pipefd[0]);
    if (m_pipefd[1] >= 0)
        ::close(m_pipefd[1]);
    s_instance = nullptr;

    // Restore default handlers only for signals we actually intercepted.
    for (auto it = m_callbacks.begin(); it != m_callbacks.end(); ++it)
        std::signal(it.key(), SIG_DFL);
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

    ensurePipeReady();

    // If replacing an existing callback for this signal, don't double-retain
    // and don't re-install the OS handler.
    if (!m_callbacks.contains(signo)) {
        m_tracker.retain();
        std::signal(signo, signalHandler);
    }
    m_callbacks.insert(signo, callback);
}

// -----------------------------------------------------------------------------

void SignalHandler::ensurePipeReady()
{
    if (m_installed)
        return;
    m_installed = true;
    s_instance = this;

    if (::pipe(m_pipefd) != 0)
        return;

    m_notifier = new QSocketNotifier(m_pipefd[0], QSocketNotifier::Read, this);
    connect(m_notifier, &QSocketNotifier::activated,
            this, &SignalHandler::onPipeActivated);
    // OS signal handlers are installed per-signal in registerCallback.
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
            QJSValue result = it.value().call();
            if (result.isError()) {
                qWarning("Uncaught exception in signal handler: %s",
                         qPrintable(result.toString()));
            }
        }
    }
}

// -----------------------------------------------------------------------------

void SignalHandler::signalHandler(int signo)
{
    if (!s_instance)
        return;
    char c = static_cast<char>(signo);
    // Async-signal-safe: write is OK. Suppress deprecation for ::write.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
    ::write(s_instance->m_pipefd[1], &c, 1);
#pragma GCC diagnostic pop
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
