// A Qt Widgets program with a JavaScript console: type an expression, Enter shows the result.
// The runtime shares the event loop of the program. The window is `ui` in a script: ui.echo('hi').
//
// Built if there is Qt Widgets: build/qore-embed-gui. Without a display, QT_QPA_PLATFORM=offscreen.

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

    // Returns the text of the result, for --selftest.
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

    // For scripts, which see Q_INVOKABLE methods and slots.
    Q_INVOKABLE void echo(const QString& msg) { m_log->appendPlainText(msg); }

private:
    QQmlEngine*     m_engine;
    QPlainTextEdit* m_log;
    QLineEdit*      m_input;
};

int main(int argc, char** argv)
{
    QApplication app(argc, argv);

    // The window stays when no script runs, and exit() and signals are the program's own.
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

    // For the tests: one line, no window.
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
