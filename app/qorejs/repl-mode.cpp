#include "repl-mode.h"

#include "repl.h"
#include "tui-host.h"
#include "event-tracker.h"

#include <QCoreApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QSocketNotifier>
#include <QTextStream>
#include <QUrl>

#include <cstdio>
#include <unistd.h>

// Writes as scriptMessageHandler() in main.cpp does, so that the order with console.log is right.

ReplSession::ReplSession(QQmlEngine& engine, QObject* parent)
    : QObject(parent), m_engine(engine), m_tty(::isatty(STDIN_FILENO) != 0)
{
    m_repl = new Repl(engine, this);
    m_notifier = new QSocketNotifier(STDIN_FILENO, QSocketNotifier::Read, this);
    connect(m_notifier, &QSocketNotifier::activated, this, [this]{ onReadyRead(); });
    prompt();
}

void ReplSession::prompt()
{
    if (!m_tty)
        return;   // piped input: don't spray prompts into the byte stream
    fputs(m_buffer.isEmpty() ? "> " : "... ", stderr);
}

void ReplSession::onReadyRead()
{
    char buf[4096];
    ssize_t n = ::read(STDIN_FILENO, buf, sizeof(buf));
    if (n <= 0) {
        // EOF — Ctrl-D on an empty line, or a closed pipe. End the loop.
        if (m_tty) {
            fputc('\n', stderr);
        } else if (!m_pending.isEmpty() || !m_buffer.isEmpty()) {
            // The last line of a pipe may have no newline. A block it leaves open is reported by
            // the engine.
            m_buffer += QString::fromUtf8(m_pending);
            m_pending.clear();
            evaluateBuffer();
        }
        quit();
        return;
    }

    m_pending.append(buf, int(n));

    // A terminal gives one line at a time, a pipe any piece of its text.
    int idx;
    while ((idx = m_pending.indexOf('\n')) >= 0) {
        QString line = QString::fromUtf8(m_pending.left(idx));
        m_pending = m_pending.mid(idx + 1);
        ingestLine(line);
        if (m_quit) {
            quit();
            return;
        }
    }
}

void ReplSession::quit()
{
    // Through the engine, where the first exit wins: an exit(3) on the last line must not be undone
    // by the end of the input behind it.
    m_notifier->setEnabled(false);
    emit m_engine.exit(0);
}

void ReplSession::ingestLine(const QString& line)
{
    m_buffer += line;
    m_buffer += u'\n';

    if (!isBalanced(m_buffer)) {
        prompt();
        return;
    }
    evaluateBuffer();
}

void ReplSession::evaluateBuffer()
{
    QString src = m_buffer.trimmed();
    m_buffer.clear();

    if (src.isEmpty()) {
        prompt();
        return;
    }
    if (src == ".exit" || src == ".quit") {
        m_quit = true;
        return;
    }
    if (src == ".help") {
        fputs(".exit            quit the REPL (Ctrl-D also works)\n"
              ".help            this message\n"
              "Expressions print their value; statements stay quiet.\n"
              "No async/await (V4): Promise results auto-print on resolve.\n",
              stderr);
        prompt();
        return;
    }

    const QString out = m_repl->evaluate(src);
    if (!out.isEmpty()) {
        fputs(out.toUtf8().constData(), stdout);
        fputc('\n', stdout);
    }
    fflush(stdout);
    prompt();
}

bool ReplSession::isBalanced(const QString& s) const
{
    return m_repl->isComplete(s);
}

int runRepl(QQmlEngine& engine, EventTracker& tracker)
{
    // An idle prompt must not end the program (quirk #5). exit() and Qt.quit() still do.
    tracker.disableAutoQuit();
    new ReplSession(engine, &engine);
    return -1;   // caller does `return app.exec();`
}

int runReplTui(QQmlEngine& engine, EventTracker& tracker)
{
    // As in runRepl().
    tracker.disableAutoQuit();

    // Only here: `tui` needs a front-end that can show a modal. Before create(), for the
    // Connections of the document.
    TuiHost::install(engine);

    QQmlComponent comp(&engine, QUrl(QStringLiteral("qrc:/qorejs/repl-tui.qml")));
    if (comp.isError()) {
        QTextStream(stderr) << "qorejs: REPL UI load error:\n"
                            << comp.errorString();
        return 1;
    }
    QObject* root = comp.create();
    if (!root) {
        QTextStream(stderr) << "qorejs: REPL UI failed to instantiate\n";
        return 1;
    }
    root->setParent(&engine);   // live across app.exec()
    return -1;
}
