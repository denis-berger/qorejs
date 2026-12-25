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

// stdio writes here mirror scriptMessageHandler in main.cpp (fputs/fputc +
// fflush) so REPL output interleaves cleanly with console.log, which routes
// through the same handler.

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
            // The last line of a pipe need not end in a newline, and a block it
            // leaves open will not be closed any more: let the engine report it.
            m_buffer += QString::fromUtf8(m_pending);
            m_pending.clear();
            evaluateBuffer();
        }
        quit();
        return;
    }

    m_pending.append(buf, int(n));

    // Process every complete line. Canonical TTY input delivers one line per
    // read; a pipe may deliver several at once (or a partial tail — left in
    // m_pending for the next ready-read).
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
    // Through the engine's own exit path (exit.cpp), where the first request
    // wins: an exit(3) on the last line must not be undone by the EOF behind it.
    m_notifier->setEnabled(false);
    emit m_engine.exit(0);
}

void ReplSession::ingestLine(const QString& line)
{
    m_buffer += line;
    m_buffer += u'\n';

    // Hold incomplete blocks under a continuation prompt (cheap heuristic —
    // V4 gives no incomplete-parse signal, so we balance-delimit instead).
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
    // The delimiter-balance heuristic lives in the shared Repl core, so the
    // cooked-mode and Tui front-ends agree on what counts as a complete block.
    return m_repl->isComplete(s);
}

int runRepl(QQmlEngine& engine, EventTracker& tracker)
{
    // Keep the loop alive across idle evals; the 5 ms auto-quit (quirk #5)
    // must never fire mid-session. exit()/Qt.quit() still terminate normally
    // via ExitHelper, which bypasses the tracker.
    tracker.disableAutoQuit();
    new ReplSession(engine, &engine);
    return -1;   // caller does `return app.exec();`
}

int runReplTui(QQmlEngine& engine, EventTracker& tracker)
{
    // Same lifetime contract as runRepl: keep the loop alive (the InlineRegion
    // owns stdin in raw mode and quits via Qt.quit()/Ctrl-C, not the tracker).
    tracker.disableAutoQuit();

    // The `tui` global exists only here: it needs a front-end that can host a
    // modal. Cooked mode installs nothing, so scripts feature-detect with
    // `typeof tui !== "undefined"`. Install BEFORE create() so the document's
    // Connections { target: tui } resolves.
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
