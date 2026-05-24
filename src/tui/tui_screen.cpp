#include "tui_screen.h"

#include "tui/terminal/raw_mode.h"
#include "tui/render/unicode_width.h"

#include <QQmlEngine>
#include <QCoreApplication>
#include <QThread>

#include <sys/ioctl.h>
#include <unistd.h>

#include <cstdlib>

TuiScreen* TuiScreen::s_active = nullptr;

TuiScreen::TuiScreen(QObject* parent) : TuiItem(parent) {}

TuiScreen::~TuiScreen() {
    if (s_active == this) s_active = nullptr;
}

void TuiScreen::componentComplete() {
    TuiItem::componentComplete();

    QQmlEngine* eng = qmlEngine(this);
    auto fail = [&](const char* msg) {
        if (eng) eng->throwError(QString::fromLatin1(msg));
    };

    if (s_active) {
        fail("Tui.Screen: only one instance allowed per process");
        return;
    }
    if (QCoreApplication::instance() &&
        QThread::currentThread() != QCoreApplication::instance()->thread()) {
        fail("Tui.Screen: cannot be constructed on a worker thread");
        return;
    }
    if (!isatty(STDOUT_FILENO)) {
        qWarning("Tui.Screen: stdout is not a terminal");
        return;
    }

    s_active   = this;
    m_rawMode  = std::make_unique<RawMode>();
    m_tier     = tui::detectColorTier();

    // Watch stdin for Ctrl-C (0x03) in raw mode — the terminal no longer
    // generates SIGINT, so without this there's no way to exit.
    m_stdinNotifier = new QSocketNotifier(STDIN_FILENO, QSocketNotifier::Read, this);
    connect(m_stdinNotifier, &QSocketNotifier::activated, this, &TuiScreen::onStdinReady);

    doRender();
}

void TuiScreen::scheduleRender() {
    if (m_renderPending) return;
    m_renderPending = true;
    QTimer::singleShot(0, this, [this]() { doRender(); });
}

void TuiScreen::doRender() {
    m_renderPending = false;

    struct winsize ws;
    int cols = 80;
    int rows = 24;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0) {
        if (ws.ws_col > 0) cols = ws.ws_col;
        if (ws.ws_row > 0) rows = ws.ws_row;
    }

    if (m_buffer.cols() != cols || m_buffer.rows() != rows)
        m_buffer.resize(cols, rows);

    // --- Yoga layout pass ---
    YGNodeStyleSetWidth(yogaNode(), float(cols));
    YGNodeStyleSetHeight(yogaNode(), float(rows));

    // Apply attached properties to all items in the tree.
    for (int i = 0; i < childCount(); ++i)
        applyAttachedPropsTree(childAt(i));

    YGNodeCalculateLayout(yogaNode(), float(cols), float(rows), YGDirectionLTR);
    applyLayoutResults();
    // --- end layout ---

    m_buffer.clear();

    for (int i = 0; i < childCount(); ++i)
        paintTree(childAt(i));

    QByteArray out;
    tui::emitFull(m_buffer, m_tier, out);
    ::write(STDOUT_FILENO, out.constData(), out.size());
}

void TuiScreen::paintTree(TuiItem* item) {
    if (!item->isVisible()) return;
    item->paint(m_buffer, m_tier);
    for (int i = 0; i < item->childCount(); ++i)
        paintTree(item->childAt(i));
}

void TuiScreen::applyAttachedPropsTree(TuiItem* item) {
    item->applyAttachedProps();
    for (int i = 0; i < item->childCount(); ++i)
        applyAttachedPropsTree(item->childAt(i));
}

QString TuiScreen::inspect() const {
    QString result;
    for (int r = 0; r < m_buffer.rows(); ++r) {
        QString line;
        for (int c = 0; c < m_buffer.cols(); ++c) {
            const tui::Cell& cell = m_buffer.cellAt(c, r);
            if (cell.ch == tui::kWideContinuation) continue;
            if (cell.ch < 0x20) {
                line += QLatin1Char(' ');
            } else {
                QByteArray utf8;
                tui::appendUtf8(utf8, cell.ch);
                line += QString::fromUtf8(utf8);
            }
        }
        // Trim trailing spaces.
        int end = line.size();
        while (end > 0 && line.at(end - 1) == QLatin1Char(' ')) --end;
        line.truncate(end);
        if (r > 0) result += QLatin1Char('\n');
        result += line;
    }
    return result;
}

void TuiScreen::onStdinReady() {
    char buf[64];
    ssize_t n = ::read(STDIN_FILENO, buf, sizeof(buf));
    if (n <= 0) return;
    for (ssize_t i = 0; i < n; ++i) {
        if (static_cast<unsigned char>(buf[i]) == 0x03) {  // Ctrl-C
            QCoreApplication::exit(0);
            return;
        }
    }
}
