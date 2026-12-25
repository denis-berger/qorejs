// What a host that embeds the runtime can rely on with several engines on one
// thread. Built with the embedding examples, run by test-shared-tracker.sh.
// (plans/030-global-review.md, R2-7, R2-18, R2-25)

#include "event-tracker.h"
#include "runtime-setup.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QQmlEngine>
#include <QTextStream>
#include <QTimer>

#include <csignal>
#include <memory>

static int s_failed = 0;

static void check(bool ok, const char* what)
{
    QTextStream(stdout) << (ok ? "ok: " : "FAIL: ") << what << "\n";
    s_failed += ok ? 0 : 1;
}

// A loop of its own: processEvents() alone would not run deleteLater().
static void spin(int ms)
{
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

static std::unique_ptr<QQmlEngine> makeEngine(EventTracker& tracker)
{
    auto engine = std::make_unique<QQmlEngine>();
    RuntimeOptions opts;
    opts.installExitGlobal = false;
    opts.maxSessions = 1;
    installRuntimeOn(*engine, tracker, opts);
    engine->evaluate(QStringLiteral("var got = []"));
    return engine;
}

static QString got(QQmlEngine& engine)
{
    return engine.evaluate(QStringLiteral("got.join()")).toString();
}

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    EventTracker tracker;
    tracker.setQuitFn([] {});

    auto a = makeEngine(tracker);
    check(a->evaluate(QStringLiteral(
              "var s = new Session(), t = new Session(); s.valid && !t.valid")).toBool(),
          "maxSessions = 1 allows one session, not two");
    a->evaluate(QStringLiteral("s.destroy()"));
    spin(20);

    // Each engine gets the signals it asked for; the last one a shared signal.
    auto b = makeEngine(tracker);
    a->evaluate(QStringLiteral("['SIGUSR1', 'SIGHUP'].forEach(s => onSignal(s, () => got.push(s)))"));
    b->evaluate(QStringLiteral("['SIGUSR2', 'SIGHUP'].forEach(s => onSignal(s, () => got.push(s)))"));
    for (int s : { SIGUSR1, SIGUSR2, SIGHUP }) {
        std::raise(s);
        spin(20);
    }
    check(got(*a) == QLatin1String("SIGUSR1"), "the first engine keeps its signal");
    check(got(*b) == QLatin1String("SIGUSR2,SIGHUP"), "the second gets its own and the shared one");

    b.reset();
    std::raise(SIGHUP);
    spin(20);
    check(got(*a) == QLatin1String("SIGUSR1,SIGHUP"), "the shared one goes back when the second is gone");

    a->evaluate(QStringLiteral("setInterval(() => {}, 1000); signalToPromise(new QTimer(), 'timeout')"));
    const int held = tracker.count();
    check(held == 4, qPrintable(QStringLiteral("two signals, a timer and a promise: %1 held").arg(held)));
    a.reset();
    check(tracker.count() == 0, "nothing is held for an engine that is gone");
    return s_failed ? 1 : 0;
}
