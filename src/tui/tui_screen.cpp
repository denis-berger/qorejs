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

    // Watch stdin for key events in raw mode.
    m_stdinNotifier = new QSocketNotifier(STDIN_FILENO, QSocketNotifier::Read, this);
    connect(m_stdinNotifier, &QSocketNotifier::activated, this, &TuiScreen::onStdinReady);

    // Escape-sequence timeout: when the parser sits in the Escape state
    // for 50 ms without more data, treat it as a standalone Escape press.
    m_escapeTimer = new QTimer(this);
    m_escapeTimer->setSingleShot(true);
    connect(m_escapeTimer, &QTimer::timeout, this, &TuiScreen::onEscapeTimeout);

    doRender();

    // Grant initial focus to the first focusable item (DFS order).
    grantInitialFocus();
}

void TuiScreen::scheduleRender() {
    if (m_renderPending) return;
    m_renderPending = true;
    QTimer::singleShot(0, this, [this]() {
        if (m_renderPending) doRender();
    });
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

    for (int i = 0; i < childCount(); ++i)
        applyAttachedPropsTree(childAt(i));

    YGNodeCalculateLayout(yogaNode(), float(cols), float(rows), YGDirectionLTR);
    applyLayoutResults();
    // --- end layout ---

    m_buffer.clear();

    for (int i = 0; i < childCount(); ++i)
        paintTree(childAt(i));

    QByteArray out;
    if (m_diffEnabled)
        tui::emitDiff(m_frontBuffer, m_buffer, m_tier, out);
    else
        tui::emitFull(m_buffer, m_tier, out);
    m_lastOutput = out;
    ::write(STDOUT_FILENO, out.constData(), out.size());
    m_frontBuffer = m_buffer;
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
        int end = line.size();
        while (end > 0 && line.at(end - 1) == QLatin1Char(' ')) --end;
        line.truncate(end);
        if (r > 0) result += QLatin1Char('\n');
        result += line;
    }
    return result;
}

QString TuiScreen::lastOutputString() const {
    return QString::fromUtf8(m_lastOutput);
}

void TuiScreen::setDiffEnabled(bool v) {
    if (m_diffEnabled == v) return;
    m_diffEnabled = v;
    emit diffEnabledChanged();
}

void TuiScreen::onStdinReady() {
    char buf[64];
    ssize_t n = ::read(STDIN_FILENO, buf, sizeof(buf));
    if (n <= 0) return;

    m_keyParser.feed(buf, static_cast<size_t>(n));

    // Arm the escape timer if the parser is waiting for more bytes.
    if (m_keyParser.state() == tui::KeyParser::StEscape &&
        !m_escapeTimer->isActive())
        m_escapeTimer->start(50);

    while (m_keyParser.hasEvent()) {
        tui::KeyEvent ev = m_keyParser.nextEvent();

        // Ctrl-C (byte 0x03, arrives as key=0x03 with Ctrl)
        if (ev.key == tui::Key(0x03)) {
            emit interrupted();
            QCoreApplication::exit(0);
            return;
        }

        dispatchKeyEvent(ev);
    }
}

void TuiScreen::onEscapeTimeout() {
    m_keyParser.flushEscape();
    while (m_keyParser.hasEvent()) {
        tui::KeyEvent ev = m_keyParser.nextEvent();
        if (ev.key == tui::Key(0x03)) {
            emit interrupted();
            QCoreApplication::exit(0);
            return;
        }
        dispatchKeyEvent(ev);
    }
}

void TuiScreen::dispatchKeyEvent(const tui::KeyEvent& ev) {
    if (m_dispatching) return;
    m_dispatching = true;

    // Store in last* properties so QML handlers can read modifiers/text.
    if (m_lastKey != int(ev.key)) {
        m_lastKey = int(ev.key);
        emit lastKeyChanged();
    }
    if (m_lastModifiers != ev.modifiers) {
        m_lastModifiers = ev.modifiers;
        emit lastModifiersChanged();
    }
    if (m_lastText != ev.text) {
        m_lastText = ev.text;
        emit lastTextChanged();
    }

    // Tab / Shift-Tab → focus navigation (unless Ctrl is held).
    if (ev.key == tui::Tab && !(ev.modifiers & tui::Ctrl)) {
        if (ev.modifiers & tui::Shift)
            focusPrevious();
        else
            focusNext();
        m_dispatching = false;
        return;
    }

    // Deliver to focused item, bubble up through parent chain.
    if (m_focusedItem) {
        TuiItem* target = m_focusedItem;
        while (target && target != this) {
            target->keyEvent(int(ev.key), ev.text);
            // If the handler changed focus, stop bubbling.
            if (m_focusedItem != target) break;
            target = qobject_cast<TuiItem*>(target->parent());
        }
    }

    // Screen always gets the event.
    emit keyPressed(int(ev.key), ev.text);

    m_dispatching = false;
}

// --- Focus management ---

void TuiScreen::requestFocus(TuiItem* item) {
    setFocusedItem(item);
}

void TuiScreen::focusNext() {
    QVector<TuiItem*> items;
    collectFocusableItems(this, items);
    if (items.isEmpty()) return;

    int idx = items.indexOf(m_focusedItem);
    int next = (idx + 1) % items.size();
    setFocusedItem(items[next]);
}

void TuiScreen::focusPrevious() {
    QVector<TuiItem*> items;
    collectFocusableItems(this, items);
    if (items.isEmpty()) return;

    int idx = items.indexOf(m_focusedItem);
    int prev = (idx <= 0) ? items.size() - 1 : idx - 1;
    setFocusedItem(items[prev]);
}

void TuiScreen::collectFocusableItems(TuiItem* root, QVector<TuiItem*>& out) {
    for (int i = 0; i < root->childCount(); ++i) {
        TuiItem* child = root->childAt(i);
        if (!child->isVisible()) continue;
        if (child->focus())
            out.append(child);
        collectFocusableItems(child, out);
    }
}

void TuiScreen::setFocusedItem(TuiItem* item) {
    if (m_focusedItem == item) return;
    if (m_focusedItem)
        m_focusedItem->setActiveFocusInternal(false);
    m_focusedItem = item;
    if (m_focusedItem)
        m_focusedItem->setActiveFocusInternal(true);
}

void TuiScreen::grantInitialFocus() {
    QVector<TuiItem*> items;
    collectFocusableItems(this, items);
    if (!items.isEmpty())
        setFocusedItem(items.first());
}
