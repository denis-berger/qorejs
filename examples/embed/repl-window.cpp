// repl-window — embedding demo with a Qt GUI (QApplication + QWidgets).
//
// A minimal JS REPL window: type an expression, press Enter, see the result.
// The qorejs runtime is embedded into the app via installRuntimeOn() and shares
// the GUI's event loop — exactly how a real Qt app would host a scripting
// console. The window itself is exposed to JS as `ui`, so scripts can call back
// into the GUI (e.g. `ui.echo('hi')`), demonstrating a live host QObject.
//
// Only this example links Qt6::Widgets; the qorejs binary and qore-runtime lib
// stay Core+Qml. Built only when Qt Widgets is found (see CMakeLists.txt) →
// build/qore-embed-gui. Run from the build dir so the Qore/Tui plugins resolve;
// on a headless box use QT_QPA_PLATFORM=offscreen.

#include "runtime-setup.h"
#include "event-tracker.h"

#include <QApplication>
#include <QJSValue>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QQmlEngine>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>
#include <QDebug>

class ReplWindow : public QWidget {
    Q_OBJECT
public:
    explicit ReplWindow(QQmlEngine* engine, QWidget* parent = nullptr)
        : QWidget(parent), m_engine(engine)
    {
        setWindowTitle(QStringLiteral("qorejs embedded REPL"));
        resize(560, 360);

        m_log = new QPlainTextEdit(this);
        m_log->setReadOnly(true);
        m_input = new QLineEdit(this);
        m_input->setPlaceholderText(QStringLiteral("JS expression, then Enter (try: ui.echo('hi'); 6*7)"));

        auto* layout = new QVBoxLayout(this);
        layout->addWidget(m_log);
        layout->addWidget(m_input);

        connect(m_input, &QLineEdit::returnPressed, this, [this] {
            const QString src = m_input->text();
            if (src.isEmpty())
                return;
            runLine(src);
            m_input->clear();
        });
    }

    // Evaluate one line in the embedded engine, echoing input + result to the
    // log. Returns the result text (used by --selftest).
    QString runLine(const QString& src)
    {
        m_log->appendPlainText(QStringLiteral("> ") + src);
        QJSValue r = m_engine->evaluate(src, QStringLiteral("<repl>"));
        const QString text = r.isError()
            ? QStringLiteral("Error: ") + r.toString()
            : r.toString();
        m_log->appendPlainText(text);
        return text;
    }

    QString logText() const { return m_log->toPlainText(); }

    // Callable from JS as `ui.echo(...)` — a live host QObject method
    // (Q_INVOKABLE per V4 quirk #16) that mutates the GUI.
    Q_INVOKABLE void echo(const QString& msg) { m_log->appendPlainText(msg); }

private:
    QQmlEngine*     m_engine;
    QPlainTextEdit* m_log;
    QLineEdit*      m_input;
};

int main(int argc, char** argv)
{
    QApplication app(argc, argv);

    // Host owns the loop — disable the runtime's auto-quit so the window stays
    // open when the script is idle, and keep exit()/signal handling out of the app.
    EventTracker tracker;
    tracker.setQuitFn([] {});

    QQmlEngine engine;
    RuntimeOptions opts;
    opts.installExitGlobal   = false;
    opts.installPosixSignals = false;
    installRuntimeOn(engine, tracker, opts);

    ReplWindow w(&engine);
    QQmlEngine::setObjectOwnership(&w, QQmlEngine::CppOwnership);   // host owns the window
    engine.globalObject().setProperty("ui", engine.newQObject(&w));  // expose live QObject

    // Headless smoke path: evaluate a canned line, report to stdout, quit. The
    // window is never shown (no mapped top-level → no offscreen-QPA noise);
    // embedding + eval don't need a visible window.
    const bool selftest = app.arguments().contains(QStringLiteral("--selftest"));
    if (!selftest)
        w.show();

    if (selftest) {
        QTimer::singleShot(0, &app, [&] {
            const QString r = w.runLine(QStringLiteral("ui.echo('hi from JS'); 6*7"));
            qInfo().noquote() << "selftest result:" << r;
            qInfo().noquote() << "selftest log:" << w.logText().replace('\n', QLatin1String(" | "));
            QTimer::singleShot(50, &app, &QApplication::quit);
        });
    }

    return app.exec();
}

#include "repl-window.moc"
