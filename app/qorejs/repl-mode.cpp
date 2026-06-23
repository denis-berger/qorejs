#include "repl-mode.h"

#include "repl.h"
#include "event-tracker.h"

#include <QCoreApplication>
#include <QQmlEngine>
#include <QSocketNotifier>

#include <cstdio>
#include <unistd.h>

// stdio writes here mirror scriptMessageHandler in main.cpp (fputs/fputc +
// fflush) so REPL output interleaves cleanly with console.log, which routes
// through the same handler.

ReplSession::ReplSession(QQmlEngine& engine, QObject* parent)
    : QObject(parent), m_tty(::isatty(STDIN_FILENO) != 0)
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
        if (m_tty)
            fputc('\n', stderr);
        QCoreApplication::exit(m_exitCode);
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
            QCoreApplication::exit(m_exitCode);
            return;
        }
    }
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

    QString src = m_buffer.trimmed();
    m_buffer.clear();

    if (src.isEmpty()) {
        prompt();
        return;
    }
    if (src == ".exit" || src == ".quit") {
        m_quit = true;
        m_exitCode = 0;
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
    int depth = 0;
    enum { Code, LineComment, BlockComment, String } state = Code;
    QChar quote;
    bool escape = false;
    for (int i = 0; i < s.size(); ++i) {
        const QChar c = s.at(i);
        const QChar n = (i + 1 < s.size()) ? s.at(i + 1) : QChar();
        switch (state) {
        case String:
            if (escape)            escape = false;
            else if (c == u'\\')   escape = true;
            else if (c == quote)   state = Code;
            break;
        case LineComment:
            if (c == u'\n')        state = Code;
            break;
        case BlockComment:
            if (c == u'*' && n == u'/') { state = Code; ++i; }
            break;
        default: // Code
            if (c == u'\'' || c == u'"' || c == u'`') { state = String; quote = c; }
            else if (c == u'/' && n == u'/') { state = LineComment; ++i; }
            else if (c == u'/' && n == u'*') { state = BlockComment; ++i; }
            else if (c == u'{' || c == u'(' || c == u'[') ++depth;
            else if (c == u'}' || c == u')' || c == u']') --depth;
            break;
        }
    }
    // Open if braces are unmatched or a string/block-comment is still open.
    return depth <= 0 && state != String && state != BlockComment;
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
