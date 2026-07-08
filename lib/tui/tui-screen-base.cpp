#include "tui-screen-base.h"
#include "tui-popup.h"
#include "tui/terminal/buffer-ansi-tty.h"
#include "tui/terminal/headless-ansi-tty.h"
#include "tui/terminal/local-ansi-tty.h"
#include "tui/terminal/raw-mode.h"
#include "tui/render/unicode-width.h"

#include <QQmlEngine>
#include <QCoreApplication>
#include <QThread>
#include <QRect>

#include <unistd.h>

#include <cstdlib>

// -----------------------------------------------------------------------------

TuiScreenBase* TuiScreenBase::s_active = nullptr;
QtMessageHandler TuiScreenBase::s_previousHandler = nullptr;

// -----------------------------------------------------------------------------

TuiScreenBase::TuiScreenBase(QObject* parent)
    : TuiItem(parent)
{
    // Select the endpoint up front: QOREJS_TTY=buffer forces the in-process
    // test double (BufferAnsiTty) so a QML fixture can script keys/resizes
    // headless; otherwise isatty(stdout) picks LocalTtyAnsiTty (interactive) or
    // HeadlessTty (fixed 80x24, fd-1 pass-through, no fd/signal setup). m_tty
    // must exist in the ctor (not initTerminal) so QML property setters — e.g.
    // setMouseMode, fired by bindings before componentComplete — see a valid
    // endpoint. isatty()/qgetenv() are read-only, safe on any thread; all three
    // ctors touch no globals, so the worker-thread guard in initTerminal still
    // gates the real fd/signal setup (which lives in LocalTtyAnsiTty::start()).
    if (qgetenv("QOREJS_TTY") == "buffer")
        m_tty = std::make_unique<BufferAnsiTty>();
    else if (::isatty(STDOUT_FILENO))
        m_tty = std::make_unique<LocalTtyAnsiTty>();
    else
        m_tty = std::make_unique<HeadlessTty>();
}

// -----------------------------------------------------------------------------

void TuiScreenBase::setMouseMode(MouseMode m)
{
    if (m_mouseMode == m)
        return;
    const bool wasTracking = (m_mouseMode != None);
    const bool nowTracking = (m != None);
    m_mouseMode = m;
    if (nowTracking != wasTracking) {
        if (nowTracking) {
            m_tty->write("\x1b[?1002h");
            m_tty->write("\x1b[?1006h");
            setMouseTracking(true);
        } else {
            m_tty->write("\x1b[?1006l");
            m_tty->write("\x1b[?1002l");
            setMouseTracking(false);
        }
    }
    emit mouseModeChanged();
}

// -----------------------------------------------------------------------------

TuiScreenBase::~TuiScreenBase()
{
    if (s_active == this) {
        if (m_mouseMode != None) {
            m_tty->write("\x1b[?1006l");
            m_tty->write("\x1b[?1002l");
        }
        if (s_previousHandler) {
            qInstallMessageHandler(s_previousHandler);
            s_previousHandler = nullptr;
        }
        s_active = nullptr;
    }
}

// -----------------------------------------------------------------------------

void TuiScreenBase::initTerminal(bool altScreen)
{
    TuiItem::componentComplete();

    QQmlEngine* eng = qmlEngine(this);
    auto fail = [&](const char* msg) {
        if (eng)
            eng->throwError(QString::fromLatin1(msg));
    };

    if (s_active) {
        fail("Tui: only one Screen or InlineRegion allowed per process");
        return;
    }
    if (QCoreApplication::instance() &&
        QThread::currentThread() != QCoreApplication::instance()->thread()) {
        fail("Tui: cannot be constructed on a worker thread");
        return;
    }
    if (!m_tty->isInteractive()) {
        qWarning("Tui: stdout is not a terminal");
        return;
    }

    s_active   = this;
    m_tier     = m_tty->colorTier();

    const QSize sz = m_tty->size();
    if (sz.width() > 0)
        m_columns = sz.width();
    if (sz.height() > 0)
        m_rows = sz.height();

    // stdin + SIGWINCH are owned by the tty: it reads raw keystroke bytes
    // (dataReceived) and reports resizes (sizeChanged). dataReceived feeds the
    // KeyParser; sizeChanged → the virtual onSigwinch slot (InlineRegion
    // overrides it to re-clamp its region before the re-render).
    connect(m_tty.get(), &TuiAnsiTty::dataReceived, this, &TuiScreenBase::onTtyData);
    connect(m_tty.get(), &TuiAnsiTty::sizeChanged, this, &TuiScreenBase::onSigwinch);
    // altScreen is a LocalTty concern (TuiScreen=true, InlineRegion=false); the
    // tty consumes it in start() to enter the right RawMode. No-op on
    // HeadlessTty, but this path is unreachable there (initTerminal bailed on
    // !isInteractive above) — polymorphic regardless.
    m_tty->setAltScreen(altScreen);
    m_tty->start();

    m_escapeTimer = new QTimer(this);
    m_escapeTimer->setSingleShot(true);
    connect(m_escapeTimer, &QTimer::timeout, this, &TuiScreenBase::onEscapeTimeout);
}

// -----------------------------------------------------------------------------

void TuiScreenBase::scheduleRender()
{
    if (m_renderPending)
        return;
    m_renderPending = true;
    QTimer::singleShot(0, this, [this]() {
        if (m_renderPending)
            doRender();
    });
}

// -----------------------------------------------------------------------------

void TuiScreenBase::onSigwinch()
{
    // The tty drained the SIGWINCH self-pipe; just re-render. (InlineRegion
    // overrides this to re-clamp regionHeight from m_tty->size() first.)
    scheduleRender();
}

// -----------------------------------------------------------------------------

void TuiScreenBase::paintTree(TuiItem* item)
{
    if (!item->isVisible())
        return;
    item->paint(m_buffer, m_tier);
    if (item->border() && item->width() >= 2 && item->height() >= 2) {
        // Border style: explicit borderFg/Bg win, else the Border theme role,
        // else terminal default.  Attrs from the role are OR-merged (e.g.
        // AttrDim for subtle borders).
        tui::Style bs = item->themed(tui::Role::Border, item->borderFg(),
                                     item->borderBg());
        uint32_t bfg = (bs.fg >= 0) ? (uint32_t(bs.fg) & 0xFFFFFFu) : tui::ColorDefault;
        uint32_t bbg = (bs.bg >= 0) ? (uint32_t(bs.bg) & 0xFFFFFFu) : tui::ColorDefault;
        m_buffer.drawBorder(item->x(), item->y(), item->width(), item->height(),
                            bfg, bbg, item->borderTitle(), uint8_t(bs.attrs),
                            item->resolvedBorderGlyphs());
    }
    if (!item->clipsChildren())
        for (int i = 0; i < item->childCount(); ++i) {
            TuiItem* child = item->childAt(i);
            if (child->isOverlay())
                continue;  // painted by paintOverlays()
            paintTree(child);
        }
}

// -----------------------------------------------------------------------------

void TuiScreenBase::paintOverlays()
{
    if (m_overlays.isEmpty())
        return;

    bool anyDim = false;
    for (TuiItem* ov : m_overlays)
        if (auto* p = qobject_cast<TuiPopup*>(ov); p && p->dim()) {
            anyDim = true;
            break;
        }
    if (anyDim)
        m_buffer.applyDim();

    for (TuiItem* ov : m_overlays) {
        if (!ov->isVisible())
            continue;
        // Opaque panel: reset the overlay's rect to blank cells so the
        // (possibly dimmed) background never shows through gaps between widgets.
        for (int r = ov->y(); r < ov->y() + ov->height(); ++r)
            for (int c = ov->x(); c < ov->x() + ov->width(); ++c)
                m_buffer.setCell(c, r, tui::Cell{});
        paintTree(ov);
    }
}

// -----------------------------------------------------------------------------

TuiItem* TuiScreenBase::activeScopeRoot() const
{
    return m_overlays.isEmpty() ? const_cast<TuiScreenBase*>(this)
                                : m_overlays.last();
}

// -----------------------------------------------------------------------------

TuiItem* TuiScreenBase::topModalOverlay() const
{
    if (m_overlays.isEmpty())
        return nullptr;
    TuiItem* top = m_overlays.last();
    auto* p = qobject_cast<TuiPopup*>(top);
    return (p && p->modal()) ? top : nullptr;
}

// -----------------------------------------------------------------------------

void TuiScreenBase::addOverlay(TuiItem* overlay)
{
    if (m_overlays.contains(overlay))
        return;
    m_overlaySavedFocus.append(QPointer<TuiItem>(m_focusedItem));
    m_overlays.append(overlay);
    // Move focus into the overlay (first focusable descendant, if any).
    QVector<TuiItem*> focusable;
    collectFocusableItems(overlay, focusable);
    setFocusedItem(focusable.isEmpty() ? nullptr : focusable.first());
    scheduleRender();
}

// -----------------------------------------------------------------------------

void TuiScreenBase::removeOverlay(TuiItem* overlay)
{
    int idx = m_overlays.indexOf(overlay);
    if (idx < 0)
        return;
    TuiItem* restore = m_overlaySavedFocus.value(idx).data();
    m_overlays.removeAt(idx);
    m_overlaySavedFocus.removeAt(idx);
    // Restore focus to whatever held it before this overlay opened.
    setFocusedItem(restore);
    scheduleRender();
}

// -----------------------------------------------------------------------------

void TuiScreenBase::applyAttachedPropsTree(TuiItem* item)
{
    item->applyAttachedProps();
    for (int i = 0; i < item->childCount(); ++i)
        applyAttachedPropsTree(item->childAt(i));
}

// -----------------------------------------------------------------------------

QString TuiScreenBase::inspect() const
{
    QString result;
    for (int r = 0; r < m_buffer.rows(); ++r) {
        QString line;
        for (int c = 0; c < m_buffer.cols(); ++c) {
            const tui::Cell& cell = m_buffer.cellAt(c, r);
            if (cell.ch == tui::kWideContinuation)
                continue;
            if (cell.ch < 0x20) {
                line += QLatin1Char(' ');
            } else {
                QByteArray utf8;
                tui::appendUtf8(utf8, cell.ch);
                line += QString::fromUtf8(utf8);
            }
        }
        int end = line.size();
        while (end > 0 && line.at(end - 1) == QLatin1Char(' '))
            --end;
        line.truncate(end);
        if (r > 0)
            result += QLatin1Char('\n');
        result += line;
    }
    return result;
}

// -----------------------------------------------------------------------------

QString TuiScreenBase::lastOutputString() const
{
    return QString::fromUtf8(m_lastOutput);
}

// -----------------------------------------------------------------------------

void TuiScreenBase::ttySendInput(const QString& text)
{
    m_tty->sendInput(text.toUtf8());
}

void TuiScreenBase::ttyResize(int cols, int rows)
{
    m_tty->sendResize(cols, rows);
}

QString TuiScreenBase::ttyCapturedOutput() const
{
    return QString::fromUtf8(m_tty->capturedOutput());
}

// -----------------------------------------------------------------------------

void TuiScreenBase::setDiffEnabled(bool v)
{
    if (m_diffEnabled == v)
        return;
    m_diffEnabled = v;
    emit diffEnabledChanged();
}

// -----------------------------------------------------------------------------

void TuiScreenBase::setHardwareCursor(bool v)
{
    if (m_hardwareCursor == v)
        return;
    m_hardwareCursor = v;
    emit hardwareCursorChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

void TuiScreenBase::appendCursorSequence(QByteArray& out, int startRow) const
{
    int col = 0, row = 0, shape = 0;
    if (m_focusedItem && m_focusedItem->hardwareCursorActive() &&
        m_focusedItem->cursorInfo(col, row, shape)) {
        // CUP (1-based) to the cursor cell, set DECSCUSR shape, show cursor.
        out += "\x1b[";
        out += QByteArray::number(startRow + row);
        out += ';';
        out += QByteArray::number(col + 1);
        out += 'H';
        out += "\x1b[";
        out += QByteArray::number(shape);
        out += " q";
        out += "\x1b[?25h";
    } else {
        // No hardware cursor this frame (non-text focus, none, scrolled out,
        // virtual surface, or feature off) — keep it hidden.
        out += "\x1b[?25l";
    }
}

// -----------------------------------------------------------------------------

void TuiScreenBase::onTtyData(const QByteArray& bytes)
{
    if (bytes.isEmpty())
        return;

    m_keyParser.feed(bytes.constData(), static_cast<size_t>(bytes.size()));

    if (m_keyParser.state() == tui::KeyParser::StEscape &&
        !m_escapeTimer->isActive())
        m_escapeTimer->start(50);

    while (m_keyParser.hasEvent()) {
        tui::KeyEvent ev = m_keyParser.nextEvent();

        if (ev.key == tui::Key(0x03)) {
            emit interrupted();
            QCoreApplication::exit(0);
            return;
        }

        dispatchKeyEvent(ev);
    }

    while (m_keyParser.hasMouseEvent()) {
        tui::MouseEvent mev = m_keyParser.nextMouseEvent();
        dispatchMouseEvent(mev);
    }
}

// -----------------------------------------------------------------------------

void TuiScreenBase::onEscapeTimeout()
{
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
    while (m_keyParser.hasMouseEvent()) {
        tui::MouseEvent mev = m_keyParser.nextMouseEvent();
        dispatchMouseEvent(mev);
    }
}

// -----------------------------------------------------------------------------

void TuiScreenBase::dispatchKeyEvent(const tui::KeyEvent& ev)
{
    if (m_dispatching)
        return;
    m_dispatching = true;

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

    // Escape closes the topmost open Popup that opts into it, before any
    // widget sees the key.
    if (ev.key == tui::Escape && ev.modifiers == 0 && !m_overlays.isEmpty()) {
        if (auto* p = qobject_cast<TuiPopup*>(m_overlays.last());
            p && p->closeOnEscape()) {
            p->setOpen(false);
            m_dispatching = false;
            return;
        }
    }

    if (ev.key == tui::Tab && !(ev.modifiers & tui::Ctrl)) {
        if (ev.modifiers & tui::Shift) {
            focusPrevious();
            m_dispatching = false;
            return;
        }
        bool itemAcceptsTab = m_focusedItem && m_focusedItem->acceptsTab();
        if (!itemAcceptsTab) {
            focusNext();
            m_dispatching = false;
            return;
        }
    }

    bool handled = false;
    if (m_focusedItem) {
        TuiItem* before = m_focusedItem;
        TuiItem* target = m_focusedItem;
        while (target && target != this) {
            if (target->keyEvent(ev)) {
                handled = true;
                break;
            }
            // A handler that moved focus (without returning true) also counts
            // as consuming the key.
            if (m_focusedItem != before) {
                handled = true;
                break;
            }
            target = qobject_cast<TuiItem*>(target->parent());
        }
    }

    // Unhandled, unmodified arrow keys drive 2-D directional focus navigation.
    if (!handled && ev.modifiers == 0) {
        switch (ev.key) {
        case tui::Up:    focusInDirection(Direction::Up);    break;
        case tui::Down:  focusInDirection(Direction::Down);  break;
        case tui::Left:  focusInDirection(Direction::Left);  break;
        case tui::Right: focusInDirection(Direction::Right); break;
        default:
            break;
        }
    }

    emit keyPressed(int(ev.key), ev.text);

    m_dispatching = false;
}

// -----------------------------------------------------------------------------
// Focus management

void TuiScreenBase::requestFocus(TuiItem* item)
{
    setFocusedItem(item);
}

// -----------------------------------------------------------------------------

void TuiScreenBase::focusNext()
{
    QVector<TuiItem*> items;
    collectFocusableItems(activeScopeRoot(), items);
    if (items.isEmpty())
        return;

    int idx = items.indexOf(m_focusedItem);
    int next = (idx + 1) % items.size();
    setFocusedItem(items[next]);
}

// -----------------------------------------------------------------------------

void TuiScreenBase::focusPrevious()
{
    QVector<TuiItem*> items;
    collectFocusableItems(activeScopeRoot(), items);
    if (items.isEmpty())
        return;

    int idx = items.indexOf(m_focusedItem);
    int prev = (idx <= 0) ? items.size() - 1 : idx - 1;
    setFocusedItem(items[prev]);
}

// -----------------------------------------------------------------------------

void TuiScreenBase::collectFocusableItems(TuiItem* root, QVector<TuiItem*>& out)
{
    for (int i = 0; i < root->childCount(); ++i) {
        TuiItem* child = root->childAt(i);
        if (!child->isVisible())
            continue;
        if (child->focus())
            out.append(child);
        collectFocusableItems(child, out);
    }
}

// -----------------------------------------------------------------------------

void TuiScreenBase::setFocusedItem(TuiItem* item)
{
    if (m_focusedItem == item)
        return;
    if (m_focusedItem)
        m_focusedItem->setActiveFocusInternal(false);
    m_focusedItem = item;
    if (m_focusedItem)
        m_focusedItem->setActiveFocusInternal(true);
}

// -----------------------------------------------------------------------------

// Compute an item's absolute screen rect (`screen`) and its viewport-clipped
// visible rect (`visible`).  Items inside a clipsChildren container live in
// that container's content space (origin 0,0); this walks up the clipping
// chain, mapping each level through the container's true screen origin minus
// its scroll offset and intersecting with the container's visible viewport.
// Returns false when the item is scrolled/clipped entirely out of view, so
// directional focus navigation can skip targets the user can't see.
static bool itemScreenRects(TuiItem* item, QRect& screen, QRect& visible)
{
    const QRect local(item->x(), item->y(), item->width(), item->height());
    for (QObject* p = item->parent(); p; p = p->parent()) {
        auto* anc = qobject_cast<TuiItem*>(p);
        if (!anc)
            break;
        if (!anc->clipsChildren())
            continue;
        QRect ancScreen, ancVisible;
        if (!itemScreenRects(anc, ancScreen, ancVisible))
            return false;
        // Content origin (0,0) maps to the container's true top-left, plus any
        // inset stolen by a border, offset by how far its content has scrolled.
        const int ox = anc->contentOriginX(), oy = anc->contentOriginY();
        const QPoint origin = ancScreen.topLeft() + QPoint(ox, oy)
            - QPoint(anc->contentScrollX(), anc->contentScrollY());
        screen  = local.translated(origin);
        // Clip to the inner content viewport (the border ring is not scrollable).
        const QRect inner =
            ancScreen.adjusted(ox, oy, -ox, -oy).intersected(ancVisible);
        visible = screen.intersected(inner);
        return !visible.isEmpty();
    }
    // No clipping ancestor: coordinates are already absolute screen cells.
    screen = visible = local;
    return true;
}

// -----------------------------------------------------------------------------

void TuiScreenBase::focusInDirection(Direction dir)
{
    if (!m_focusedItem)
        return;

    QVector<TuiItem*> items;
    collectFocusableItems(activeScopeRoot(), items);
    if (items.size() < 2)
        return;

    // Focused item's visible rectangle edges (in absolute screen coords).
    QRect fScreen, fVisible;
    if (!itemScreenRects(m_focusedItem, fScreen, fVisible))
        return;
    const int fl = fVisible.left();
    const int ft = fVisible.top();
    const int fr = fVisible.left() + fVisible.width();
    const int fb = fVisible.top() + fVisible.height();

    TuiItem*  best        = nullptr;
    bool      bestOverlap = false;
    int       bestPrimary = 0;   // gap along the movement axis (>= 0)
    int       bestPerp    = 0;   // perpendicular centre distance

    for (TuiItem* cand : items) {
        if (cand == m_focusedItem)
            continue;

        // Skip candidates scrolled/clipped out of their container's viewport.
        QRect cScreen, cVisible;
        if (!itemScreenRects(cand, cScreen, cVisible))
            continue;
        const int cl = cVisible.left();
        const int ct = cVisible.top();
        const int cr = cVisible.left() + cVisible.width();
        const int cb = cVisible.top() + cVisible.height();

        int  primary;
        bool overlap;
        switch (dir) {
        case Direction::Right:
            if (cl < fr)
                continue;                 // must be to the right
            primary = cl - fr;
            overlap = ct < fb && cb > ft;           // vertical span overlaps
            break;
        case Direction::Left:
            if (cr > fl)
                continue;
            primary = fl - cr;
            overlap = ct < fb && cb > ft;
            break;
        case Direction::Down:
            if (ct < fb)
                continue;                  // must be below
            primary = ct - fb;
            overlap = cl < fr && cr > fl;           // horizontal span overlaps
            break;
        case Direction::Up:
        default:
            if (cb > ft)
                continue;
            primary = ft - cb;
            overlap = cl < fr && cr > fl;
            break;
        }

        // Perpendicular centre distance, used as a tiebreak.
        int perp;
        if (dir == Direction::Left || dir == Direction::Right)
            perp = qAbs((ct + cb) - (ft + fb));     // doubled centres cancel
        else
            perp = qAbs((cl + cr) - (fl + fr));

        // Prefer overlap, then nearest along-axis gap, then nearest centre.
        bool better;
        if (!best)
            better = true;
        else if (overlap != bestOverlap)
            better = overlap;                       // overlapping always wins
        else if (primary != bestPrimary)
            better = primary < bestPrimary;
        else
            better = perp < bestPerp;

        if (better) {
            best        = cand;
            bestOverlap = overlap;
            bestPrimary = primary;
            bestPerp    = perp;
        }
    }

    if (best)
        setFocusedItem(best);
}

// -----------------------------------------------------------------------------

void TuiScreenBase::grantInitialFocus()
{
    QVector<TuiItem*> items;
    collectFocusableItems(this, items);
    if (!items.isEmpty())
        setFocusedItem(items.first());
}

// -----------------------------------------------------------------------------
// Console redirect

void TuiScreenBase::tuiMessageHandler(QtMsgType type,
                                      const QMessageLogContext& ctx,
                                      const QString& msg)
{
    static bool s_inHandler = false;
    if (s_inHandler || !s_active) {
        if (s_previousHandler)
            s_previousHandler(type, ctx, msg);
        return;
    }
    s_inHandler = true;

    // Forward-declared in tui-inline-region.h; checked at runtime via
    // QMetaObject::invokeMethod to avoid a hard dependency from the base.
    bool handled = false;
    if (s_active->metaObject()->indexOfMethod("log(QString)") >= 0) {
        QString routed = msg;
        if (type == QtWarningMsg)
            routed = QStringLiteral("warn: ") + msg;
        else if (type == QtCriticalMsg || type == QtFatalMsg)
            routed = QStringLiteral("error: ") + msg;
        handled = QMetaObject::invokeMethod(s_active, "log",
                                            Q_ARG(QString, routed));
    }

    if (!handled) {
        // TuiScreen (fullscreen) — suppress to avoid frame corruption.
    }

    s_inHandler = false;
}

// -----------------------------------------------------------------------------
// Mouse dispatch

TuiItem* TuiScreenBase::itemAt(int col, int row, TuiItem* root)
{
    // Find the deepest mouseEnabled item whose rect contains (col, row).
    for (int i = root->childCount() - 1; i >= 0; --i) {
        TuiItem* child = root->childAt(i);
        if (!child->isVisible())
            continue;
        if (col >= child->x() && col < child->x() + child->width() &&
            row >= child->y() && row < child->y() + child->height()) {
            TuiItem* deeper = itemAt(col, row, child);
            if (deeper)
                return deeper;
            if (child->effectiveMouseEnabled())
                return child;
        }
    }
    return nullptr;
}

// -----------------------------------------------------------------------------

static void dispatchByAction(TuiItem* item, TuiMouseEvent* ev,
                             tui::MouseAction action)
{
    switch (action) {
    case tui::MousePress:       item->mousePressEvent(ev); break;
    case tui::MouseRelease:     item->mouseReleaseEvent(ev); break;
    case tui::MouseMove:        item->mouseMoveEvent(ev); break;
    case tui::MouseScrollUp:
    case tui::MouseScrollDown:  item->wheelEvent(ev); break;
    }
}

// -----------------------------------------------------------------------------

void TuiScreenBase::dispatchMouseEvent(const tui::MouseEvent& mev)
{
    if (!m_mouseEvent)
        m_mouseEvent = new TuiMouseEvent(this);
    TuiMouseEvent* ev = m_mouseEvent;
    ev->m_button     = mev.button;
    ev->m_x          = mev.col;
    ev->m_y          = mev.row;
    ev->m_modifiers  = mev.modifiers;
    ev->m_wheelDelta = (mev.action == tui::MouseScrollUp)   ?  1 :
                       (mev.action == tui::MouseScrollDown) ? -1 : 0;

    // Press grabs the accepting item; subsequent move/release route to it
    // until release clears the grab, mirroring Qt's implicit grab.
    TuiItem* target = nullptr;
    if (m_mouseGrabber &&
        (mev.action == tui::MouseRelease || mev.action == tui::MouseMove)) {
        target = m_mouseGrabber;
    } else if (TuiItem* modal = topModalOverlay()) {
        // Modal: hit-test is confined to the overlay's subtree; clicks outside
        // it are blocked (and optionally close the popup).
        bool inside = mev.col >= modal->x() && mev.col < modal->x() + modal->width() &&
                      mev.row >= modal->y() && mev.row < modal->y() + modal->height();
        if (!inside) {
            if (mev.action == tui::MousePress)
                if (auto* p = qobject_cast<TuiPopup*>(modal); p && p->closeOnClickOutside())
                    p->setOpen(false);
            return;  // consume — the modal swallows background clicks
        }
        target = itemAt(mev.col, mev.row, modal);
        if (!target && modal->effectiveMouseEnabled())
            target = modal;
    } else {
        target = itemAt(mev.col, mev.row, this);
        if (!target && effectiveMouseEnabled())
            target = this;
    }

    TuiItem* cur = target;
    while (cur) {
        ev->m_accepted = true;
        dispatchByAction(cur, ev, mev.action);

        if (ev->m_accepted) {
            if (mev.action == tui::MousePress) {
                m_mouseGrabber = cur;
                // Click-to-focus: if the accepting item or one of its
                // descendants is focusable, give it focus.
                if (cur->focus())
                    setFocusedItem(cur);
                else {
                    QVector<TuiItem*> focusable;
                    collectFocusableItems(cur, focusable);
                    if (!focusable.isEmpty())
                        setFocusedItem(focusable.first());
                }
            } else if (mev.action == tui::MouseRelease) {
                m_mouseGrabber = nullptr;
            }
            return;
        }

        // Bubble to next mouseEnabled ancestor.
        TuiItem* parent = qobject_cast<TuiItem*>(cur->parent());
        cur = nullptr;
        while (parent) {
            if (parent->effectiveMouseEnabled()) {
                cur = parent;
                break;
            }
            parent = qobject_cast<TuiItem*>(parent->parent());
        }
    }

    if (mev.action == tui::MouseRelease)
        m_mouseGrabber = nullptr;
}
