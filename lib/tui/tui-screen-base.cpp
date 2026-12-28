#include "js-hold.h"
#include "tui-screen-base.h"
#include "tui-popup.h"
#include "tui/terminal/buffer-ansi-tty.h"
#include "tui/terminal/headless-ansi-tty.h"
#include "tui/terminal/local-ansi-tty.h"
#include "tui/terminal/raw-mode.h"
#include "tui/terminal/auto-ansi-tty.h"
#include "tui/terminal/stream-ansi-tty.h"
#include "tui/terminal/telnet-ansi-tty.h"
#include "tui/render/unicode-width.h"

#include <QQmlComponent>
#include <QQmlEngine>
#include <QCoreApplication>
#include <QIODevice>
#include <QMutex>
#include <QScopedValueRollback>
#include <QThread>
#include <QRect>

#include <unistd.h>

#include <cstdlib>

// -----------------------------------------------------------------------------

QSet<TuiScreenBase*> TuiScreenBase::s_screens;
TuiScreenBase* TuiScreenBase::s_consoleScreen = nullptr;
QtMessageHandler TuiScreenBase::s_previousHandler = nullptr;
QtMessageHandler TuiScreenBase::s_recordOnly = nullptr;

// Messages come from any thread, the screen goes in its own. Recursive: a line that the
// region takes may be the reason for a message. Never destroyed: they come until the
// process is gone.
static QRecursiveMutex* consoleMutex()
{
    static QRecursiveMutex* const mutex = new QRecursiveMutex;
    return mutex;
}

// -----------------------------------------------------------------------------

TuiScreenBase::TuiScreenBase(TuiTerminalConfig::Placement placement, QObject* parent)
    : TuiItem(parent)
{
    // Select the endpoint up front: QOREJS_TTY=buffer forces the in-process
    // test double (BufferAnsiTty) so a QML fixture can script keys/resizes
    // headless; otherwise isatty(stdout) picks LocalTtyAnsiTty (interactive) or
    // HeadlessTty (fixed 80x24, fd-1 pass-through, no fd/signal setup). The tty
    // must exist in the ctor (not initTerminal) so QML property setters — e.g.
    // setMouseMode, fired by bindings before componentComplete — see a valid
    // endpoint. isatty()/qgetenv() are read-only, safe on any thread; all three
    // ctors touch no globals, so the worker-thread guard in initTerminal still
    // gates the real fd/signal setup (which lives in LocalTtyAnsiTty::start()).
    // The terminal owns the tty (moved in) plus the cell buffers + parser.
    // (A host may instead drive a Screen over a socket via the ttyDevice
    // property — the stand-in tty selected here is swapped in initTerminal.)
    std::unique_ptr<TuiAnsiTty> tty;
    if (qgetenv("QOREJS_TTY") == "buffer")
        tty = std::make_unique<BufferAnsiTty>();
    else if (::isatty(STDOUT_FILENO))
        tty = std::make_unique<LocalTtyAnsiTty>();
    else
        tty = std::make_unique<HeadlessTty>();

    TuiTerminalConfig cfg;
    cfg.placement = placement;
    m_terminal = new TuiTerminal(std::move(tty), cfg, this);
    // Relay an endpoint drop (StreamTty readChannelFinished) so the host can
    // tear down / exit when the remote side disconnects.
    connect(m_terminal, &TuiTerminal::closed, this, &TuiScreenBase::closed);
}

// -----------------------------------------------------------------------------

void TuiScreenBase::setTtyDevice(QObject* d)
{
    if (m_ttyDevice == d)
        return;
    if (m_initDone) {
        // The tty is already live; swapping now would race the render/input
        // pipeline. ttyDevice is a construction-time property.
        qWarning("Tui: ttyDevice cannot be changed after the Screen has started");
        return;
    }
    m_ttyDevice = d;
    emit ttyDeviceChanged();
}

void TuiScreenBase::setTtyProtocol(const QString& p)
{
    if (m_ttyProtocol == p)
        return;
    if (m_initDone) {
        qWarning("Tui: ttyProtocol cannot be changed after the Screen has started");
        return;
    }
    m_ttyProtocol = p;
    emit ttyProtocolChanged();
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
        // For the restore sequence.
        m_terminal->noteMouseTracking(nowTracking);
        syncMouseTracking();
    }
    emit mouseModeChanged();
}

// -----------------------------------------------------------------------------

void TuiScreenBase::syncMouseTracking()
{
    // During construction the terminal may still be the stand-in for a ttyDevice:
    // the one the host was started from. And before the handshake of a remote one
    // what is written is lost. So initTerminal() and doRender() come here too.
    const bool on = m_mouseMode != None;
    if (on == m_mouseReported || !m_initDone || !m_terminal->ready())
        return;
    m_mouseReported = on;
    TuiAnsiTty* tty = m_terminal->tty();
    // For the restore at a signal, first: one may come in between.
    if (tty->ownsControllingTerminal())
        setMouseTracking(on);
    tty->write(on ? "\x1b[?1002h\x1b[?1006h" : "\x1b[?1006l\x1b[?1002l");
}

// -----------------------------------------------------------------------------

TuiScreenBase::~TuiScreenBase()
{
    // Each screen disables its own (per-instance) mouse tracking.
    m_mouseMode = None;
    syncMouseTracking();
    // The handler stays: one that was installed after it relies on it.
    if (QMutexLocker lock(consoleMutex()); s_consoleScreen == this)
        s_consoleScreen = nullptr;
    s_screens.remove(this);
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

    // Host-supplied transport (§7.4): swap the ctor's stand-in tty for a
    // tty-wrapper over the device BEFORE the guards, so both the one-controlling-
    // terminal check and isInteractive() see the real endpoint (a host-injected
    // tty must not be rejected as a "second controlling terminal"). No-op
    // unless ttyDevice was set; the Local/Headless/Buffer auto-select paths are
    // unchanged. ttyProtocol picks the wrapper: "auto" (default — the first
    // inbound byte decides telnet vs the framed stream), or explicit
    // "stream"/"telnet".
    if (m_ttyDevice) {
        if (auto* dev = qobject_cast<QIODevice*>(m_ttyDevice)) {
            // A device that knows what is at its other end says so.
            const QString own = dev->property("ttyProtocol").toString();
            const QString protocol = m_ttyProtocol == QLatin1String("auto") && !own.isEmpty()
                                     ? own : m_ttyProtocol;
            if (protocol == QLatin1String("telnet"))
                m_terminal->replaceTty(std::make_unique<TelnetTty>(dev));
            else if (protocol == QLatin1String("stream"))
                m_terminal->replaceTty(std::make_unique<StreamTty>(dev));
            else
                m_terminal->replaceTty(std::make_unique<AutoTty>(dev));
        } else {
            qWarning("Tui: ttyDevice is not a QIODevice; ignoring");
        }
    }
    // Relaxed one-per-process guard (§6): only the controlling terminal is a
    // singleton (one set of fds 0/1 + SIGWINCH + termios). StreamTty/Buffer
    // screens own no controlling terminal and multiply freely — N on one loop.
    if (m_terminal->tty()->ownsControllingTerminal()) {
        for (TuiScreenBase* s : s_screens)
            if (s->m_terminal->tty()->ownsControllingTerminal()) {
                fail("Tui: only one controlling-terminal Screen or InlineRegion per process");
                return;
            }
    }
    if (QCoreApplication::instance() &&
        QThread::currentThread() != QCoreApplication::instance()->thread()) {
        fail("Tui: cannot be constructed on a worker thread");
        return;
    }
    if (!m_terminal->tty()->isInteractive()) {
        qWarning("Tui: stdout is not a terminal");
        return;
    }

    s_screens.insert(this);

    // Pre-seed the cached size so componentComplete (InlineRegion's region
    // clamp + region allocation) sees the real terminal dimensions before the
    // first doRender.
    const QSize sz = m_terminal->termSize();
    if (sz.width() > 0)
        m_columns = sz.width();
    if (sz.height() > 0)
        m_rows = sz.height();

    // The terminal parses raw keystroke bytes (dataReceived) into key/mouse
    // events and relays resizes (termResized). Wire its signals to the scene's
    // dispatch and to a new frame, which takes the new size.
    connect(m_terminal, &TuiTerminal::keyEvent,    this, &TuiScreenBase::dispatchKeyEvent);
    connect(m_terminal, &TuiTerminal::mouseEvent,  this, &TuiScreenBase::dispatchMouseEvent);
    connect(m_terminal, &TuiTerminal::interrupted, this, [this] {
        emit interrupted();
        // Only the screen on the LOCAL controlling terminal may end the process:
        // with per-connection sessions (one served Screen per client), a remote
        // client's Ctrl-C must tear down its own session, not the server. Same
        // predicate the one-terminal-per-process guard above uses; a served
        // document handles `onInterrupted` itself.
        if (m_quitOnInterrupt && m_terminal->tty()->ownsControllingTerminal())
            QCoreApplication::exit(0);
    });
    connect(m_terminal, &TuiTerminal::termResized, this, &TuiScreenBase::onSigwinch);
    // The next frame tells it again (syncMouseTracking).
    connect(m_terminal, &TuiTerminal::restarted, this, [this] { m_mouseReported = false; });

    // altScreen is a LocalTty concern (TuiScreen=true, InlineRegion=false); the
    // tty consumes it in start() to enter the right RawMode. No-op on
    // HeadlessTty, but this path is unreachable there (initTerminal bailed on
    // !isInteractive above) — polymorphic regardless.
    m_terminal->start(altScreen);

    // Exit restore for a non-self-restoring tty (§5.3). ~TuiTerminal calls
    // stop(), but at process exit that is too late for a socket, and never comes
    // if the host leaks its engine; a StreamTty has no atexit/signal path of its
    // own. Drive stop() at
    // aboutToQuit so the restore sequence reaches the client (leave alt-screen,
    // show cursor, disable mouse). LocalTty opts out (selfRestoresOnExit) — its
    // byte-pinned signal path stays authoritative. stop() is idempotent; for
    // InlineRegion its restore runs before that subclass's emitExitSequence.
    if (!m_terminal->tty()->selfRestoresOnExit()) {
        if (auto* app = QCoreApplication::instance())
            connect(app, &QCoreApplication::aboutToQuit,
                    this, [this] { m_terminal->stop(); });
    }
    m_initDone = true;
    syncMouseTracking();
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
    // The tty drained the SIGWINCH self-pipe; just re-render. prepareRegion() fits
    // an InlineRegion into the new size.
    scheduleRender();
}

// -----------------------------------------------------------------------------

void TuiScreenBase::doRender()
{
    m_renderPending = false;

    // §7.1: a socket-backed Screen (StreamTty) defers its first frame until the
    // client handshake establishes size + caps — otherwise the direct
    // componentComplete doRender would paint a stale 80x24 grid. The handshake's
    // sizeChanged -> onSigwinch -> scheduleRender re-arms this once ready().
    // Local/Headless/Buffer are always ready, so this gate is a no-op for them.
    // Must run before the firstRender/m_columns mutations below so a deferred
    // render leaves m_everRendered clean for the real first frame.
    if (!m_terminal->ready())
        return;
    syncMouseTracking();

    const QSize term = m_terminal->termSize();
    const int cols     = term.width();
    const int termRows = term.height();

    const bool firstRender = !m_everRendered;
    m_everRendered = true;
    const bool colsDiff = (cols != m_columns);
    const bool rowsDiff = (termRows != m_rows);
    m_columns = cols;
    m_rows    = termRows;

    // Placement-specific region prep: InlineRegion clamps regionHeight to
    // termRows-1 and pushes it to the terminal; Fullscreen is a no-op (its
    // region == the full terminal).
    prepareRegion(termRows);

    // Size the back buffer to the (placement-aware) region before painting. A
    // back/region dimension mismatch also records that the region changed size
    // since last frame — the unified trigger for resized() below.
    const QSize region = m_terminal->size();
    tui::CellBuffer& buf = m_terminal->buffer();
    bool regionChanged = false;
    if (buf.cols() != region.width() || buf.rows() != region.height()) {
        buf.resize(region.width(), region.height());
        regionChanged = true;
    }

    syncOverlays();
    recoverFocus();

    // Handlers of the size signals may change what the layout works with: `text:
    // box.width`. Such a frame is laid out again before it is drawn, but not for
    // ever: a text that is longer when its place is smaller never settles.
    for (int round = 0;; ++round) {
        m_renderPending = false;
        layoutTree();
        revealFocused();
        if (!m_renderPending)
            break;
        if (round == 10) {
            m_renderPending = false;    // or the next frame goes on with it
            if (!std::exchange(m_unsettledWarned, true))
                qWarning("Tui: the layout does not settle: a size depends on itself");
            break;
        }
    }
    m_revealFocused = false;

    buf.clear();

    const tui::ColorTier tier = m_terminal->colorTier();
    for (int i = 0; i < childCount(); ++i)
        paintTree(childAt(i), buf, tier);
    if (overlaysSupported())   // alt-screen only; an inline region has no room above
        paintOverlays(buf, tier);

    m_terminal->present(cursorInfoForFocused());

    // On the first frame m_columns/m_rows were pre-seeded by initTerminal(), so
    // colsDiff/rowsDiff are false — but the columns/rows bindings were evaluated
    // at their initial 0 and need a notify to pick up the real size. resized()
    // is reserved for genuine post-launch REGION size changes: Fullscreen's
    // region == term, so any term-size change counts; InlineRegion's region is
    // (cols, clamped regionHeight), so a term-row-only change that doesn't trip
    // the clamp leaves it steady. Both surface as regionChanged above.
    if (firstRender || colsDiff)
        emit columnsChanged();
    if (firstRender || rowsDiff)
        emit rowsChanged();
    if (regionChanged && !firstRender)
        emit resized();
}

// -----------------------------------------------------------------------------

void TuiScreenBase::layoutTree()
{
    const QSize region = m_terminal->size();
    YGNodeStyleSetWidth(yogaNode(), float(region.width()));
    YGNodeStyleSetHeight(yogaNode(), float(region.height()));

    // Containers in each other that depend on their own width (Grid) take a pass each.
    for (int pass = 0; pass < 8; ++pass) {
        m_layoutAgain = false;
        for (int i = 0; i < childCount(); ++i)
            applyAttachedPropsTree(childAt(i));
        YGNodeCalculateLayout(yogaNode(), float(region.width()), float(region.height()),
                              YGDirectionLTR);
        applyLayoutResults();
        if (!m_layoutAgain)
            break;
    }

    // First collect, then tell: a handler may destroy items and move others.
    QVector<QPair<QPointer<TuiItem>, int>> changed;
    const auto collect = [&changed](auto self, TuiItem* item) -> void {
        if (!item->isVisible())
            return;
        if (const int changes = item->takeGeometryChanges())
            changed.append({item, changes});
        for (TuiItem* child : std::as_const(item->m_children))
            self(self, child);
    };
    collect(collect, this);
    for (const auto& [item, changes] : std::as_const(changed))
        if (item)
            item->emitGeometryChanges(changes);
}

// -----------------------------------------------------------------------------

void TuiScreenBase::prepareRegion(int /*termRows*/)
{
    // Fullscreen: region == term, nothing to adjust. InlineRegion overrides.
}

// -----------------------------------------------------------------------------

void TuiScreenBase::paintTree(TuiItem* item, tui::CellBuffer& buf, tui::ColorTier tier)
{
    if (!item->isVisible())
        return;
    // Most of a long content is not seen.
    const QRect area(item->x(), item->y(), item->width(), item->height());
    if (item->childCount() == 0 && !area.isEmpty() && !buf.window().intersects(area))
        return;
    item->paint(buf, tier);
    if (item->border() && item->width() >= 2 && item->height() >= 2) {
        // Border style: explicit borderFg/Bg win, else the Border theme role,
        // else terminal default.  Attrs from the role are OR-merged (e.g.
        // AttrDim for subtle borders).
        tui::Style bs = item->themed(tui::Role::Border, item->borderFg(),
                                     item->borderBg());
        uint32_t bfg = (bs.fg >= 0) ? (uint32_t(bs.fg) & 0xFFFFFFu) : tui::ColorDefault;
        uint32_t bbg = (bs.bg >= 0) ? (uint32_t(bs.bg) & 0xFFFFFFu) : tui::ColorDefault;
        buf.drawBorder(item->x(), item->y(), item->width(), item->height(),
                       bfg, bbg, item->borderTitle(), uint8_t(bs.attrs),
                       item->resolvedBorderGlyphs());
    }
    if (!item->clipsChildren())
        for (int i = 0; i < item->childCount(); ++i) {
            TuiItem* child = item->childAt(i);
            if (child->isOverlay())
                continue;  // painted by paintOverlays()
            paintTree(child, buf, tier);
        }
}

// -----------------------------------------------------------------------------

void TuiScreenBase::paintOverlays(tui::CellBuffer& buf, tui::ColorTier tier)
{
    if (m_overlays.isEmpty())
        return;

    bool anyDim = false;
    for (const Overlay& ov : std::as_const(m_overlays))
        if (auto* p = qobject_cast<TuiPopup*>(ov.item); p && p->dim()) {
            anyDim = true;
            break;
        }
    if (anyDim)
        buf.applyDim();

    for (const Overlay& entry : std::as_const(m_overlays)) {
        TuiItem* ov = entry.item;
        if (!ov || !ov->isVisible())
            continue;
        // Opaque panel: reset the overlay's rect to blank cells so the
        // (possibly dimmed) background never shows through gaps between widgets.
        for (int r = ov->y(); r < ov->y() + ov->height(); ++r)
            for (int c = ov->x(); c < ov->x() + ov->width(); ++c)
                buf.setCell(c, r, tui::Cell{});
        paintTree(ov, buf, tier);
    }
}

// -----------------------------------------------------------------------------

// Whether `item` is `container` or in it.
static bool isInside(const QObject* item, const QObject* container)
{
    for (; item; item = item->parent())
        if (item == container)
            return true;
    return false;
}

// -----------------------------------------------------------------------------

int TuiScreenBase::overlayIndexOf(const TuiItem* item) const
{
    for (const TuiItem* it = item; it; it = it->m_parentItem) {
        if (!it->isOverlay())
            continue;
        for (int i = 0; i < m_overlays.size(); ++i)
            if (m_overlays.at(i).item == it)
                return i;
    }
    return -1;
}

// -----------------------------------------------------------------------------

int TuiScreenBase::modalIndex() const
{
    for (int i = m_overlays.size() - 1; i >= 0; --i)
        if (isModalOverlay(m_overlays.at(i).item))
            return i;
    return -1;
}

// -----------------------------------------------------------------------------

bool TuiScreenBase::isModalOverlay(const TuiItem* item) const
{
    const auto* p = qobject_cast<const TuiPopup*>(item);
    return p && p->modal();
}

// -----------------------------------------------------------------------------

bool TuiScreenBase::isShown(const TuiItem* item) const
{
    for (; item && item != this; item = item->m_parentItem)
        if (!item->isVisible())
            return false;
    return item && isVisible();
}

// -----------------------------------------------------------------------------

bool TuiScreenBase::canHaveFocus(const TuiItem* item) const
{
    return item && item != this && item->focus() && isShown(item)
        && overlayIndexOf(item) >= modalIndex();
}

// -----------------------------------------------------------------------------

void TuiScreenBase::addOverlay(TuiItem* overlay)
{
    if (!isShown(overlay) || !overlaysSupported())
        return;
    for (const Overlay& o : std::as_const(m_overlays))
        if (o.item == overlay)
            return;
    m_overlays.append({overlay, m_focusedItem});
    // Move the focus into the overlay. One that has no use for it, a note that says
    // "Saved", leaves it where it is, unless it is modal.
    if (TuiItem* first = firstFocusable(overlay))
        setFocusedItem(first);
    else if (isModalOverlay(overlay))
        setFocusedItem(nullptr);
    scheduleRender();
}

// -----------------------------------------------------------------------------

void TuiScreenBase::removeOverlay(TuiItem* overlay)
{
    int idx = 0;
    while (idx < m_overlays.size() && m_overlays.at(idx).item != overlay)
        ++idx;
    if (idx == m_overlays.size())
        return;
    const Overlay gone = m_overlays.takeAt(idx);
    // Another one opened from this one goes back to what was before both.
    for (Overlay& above : m_overlays)
        if (isInside(above.savedFocus, overlay))
            above.savedFocus = gone.savedFocus;

    const bool had = isInside(m_focusedItem, overlay);
    if (had || !m_focusedItem) {
        if (canHaveFocus(gone.savedFocus)) {
            setFocusedItem(gone.savedFocus);
        } else if (had) {
            if (overlay->m_parentItem)
                itemUnlinked(overlay, overlay->m_parentItem,
                             overlay->m_parentItem->m_children.indexOf(overlay));
            setFocusedItem(nullptr);
        }
    }
    scheduleRender();
}

// -----------------------------------------------------------------------------

void TuiScreenBase::syncOverlays()
{
    // Those that are in the tree no more, that are in a container that is hidden
    // now, or on a screen that has no room for them any more.
    for (int i = m_overlays.size() - 1; i >= 0; --i) {
        if (i >= m_overlays.size())
            continue;
        TuiItem* overlay = m_overlays.at(i).item;
        if (!overlay)
            m_overlays.removeAt(i);
        else if (!isShown(overlay) || !overlaysSupported())
            removeOverlay(overlay);
    }
    if (!overlaysSupported())
        return;
    // And those that are open and had to wait.
    QVector<QPointer<TuiItem>> open;
    const auto find = [&open](auto self, const TuiItem* item) -> void {
        for (TuiItem* child : item->m_children) {
            if (!child->isVisible())
                continue;
            if (auto* p = qobject_cast<TuiPopup*>(child); p && p->isOpen())
                open.append(child);
            self(self, child);
        }
    };
    find(find, this);
    for (const QPointer<TuiItem>& overlay : std::as_const(open))
        if (overlay)
            addOverlay(overlay);
}

// -----------------------------------------------------------------------------

bool TuiScreenBase::overlaysSupported() const
{
    return m_terminal ? m_terminal->supportsOverlays() : true;
}

// -----------------------------------------------------------------------------

bool TuiScreenBase::isDispatchingTo(const TuiItem* item) const
{
    // A handler bubbles up from the target: those of its ancestors may run.
    for (const QObject* o = m_dispatchTarget; o; o = o->parent())
        if (o == item)
            return true;
    return false;
}

// -----------------------------------------------------------------------------

void TuiScreenBase::itemDestroyed(TuiItem* item)
{
    if (item->m_parentItem)
        itemUnlinked(item, item->m_parentItem, item->m_parentItem->m_children.indexOf(item));
    // Not setFocusedItem(): a signal of an item that is being destroyed helps no one.
    if (isInside(m_focusedItem, item))
        m_focusedItem = nullptr;
    if (isInside(m_mouseGrabber, item))
        m_mouseGrabber = nullptr;
    // An open Popup, if it is one: in the destructor it does not know that any more.
    removeOverlay(item);
}

// -----------------------------------------------------------------------------

void TuiScreenBase::itemUnlinked(TuiItem* item, TuiItem* parent, int index)
{
    if (!isInside(m_focusedItem, item) && !isInside(m_focusPlaceParent, item))
        return;
    m_focusPlaceParent = parent;
    m_focusPlaceIndex = index;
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
    const tui::CellBuffer& buf = m_terminal->buffer();
    for (int r = 0; r < buf.rows(); ++r) {
        QString line;
        for (int c = 0; c < buf.cols(); ++c) {
            const tui::Cell& cell = buf.cellAt(c, r);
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
    return QString::fromUtf8(m_terminal->lastOutput());
}

// -----------------------------------------------------------------------------

void TuiScreenBase::ttySendInput(const QString& text)
{
    m_terminal->sendInput(text.toUtf8());
}

void TuiScreenBase::ttyResize(int cols, int rows)
{
    m_terminal->sendResize(cols, rows);
}

QString TuiScreenBase::ttyCapturedOutput() const
{
    return QString::fromUtf8(m_terminal->capturedOutput());
}

// -----------------------------------------------------------------------------

bool TuiScreenBase::diffEnabled() const
{
    return m_terminal->diffEnabled();
}

void TuiScreenBase::setDiffEnabled(bool v)
{
    if (m_terminal->diffEnabled() == v)
        return;
    m_terminal->setDiffEnabled(v);
    emit diffEnabledChanged();
}

// -----------------------------------------------------------------------------

void TuiScreenBase::setInterceptCtrlC(bool v)
{
    if (m_interceptCtrlC == v)
        return;
    m_interceptCtrlC = v;
    if (m_terminal)
        m_terminal->setInterceptCtrlC(v);
    emit interceptCtrlCChanged();
}

void TuiScreenBase::setQuitOnInterrupt(bool v)
{
    if (m_quitOnInterrupt == v)
        return;
    m_quitOnInterrupt = v;
    emit quitOnInterruptChanged();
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

TuiCursorInfo TuiScreenBase::cursorInfoForFocused() const
{
    TuiCursorInfo ci;   // visible == false
    int col = 0, row = 0, shape = 0;
    if (m_focusedItem && m_focusedItem->hardwareCursorActive() &&
        m_focusedItem->cursorInfo(col, row, shape)) {
        const QSize region = m_terminal->size();
        ci.visible = col >= 0 && row >= 0 && col < region.width() && row < region.height();
        ci.col     = col;
        ci.row     = row;
        ci.shape   = shape;
    }
    return ci;
}

// -----------------------------------------------------------------------------

void TuiScreenBase::dispatchKeyEvent(const tui::KeyEvent& ev)
{
    if (m_dispatching)
        return;
    const QScopedValueRollback dispatching(m_dispatching, true);
    syncOverlays();
    recoverFocus();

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
    // widget sees the key. Not one below a modal one.
    if (ev.key == tui::Escape && ev.modifiers == 0) {
        for (int i = m_overlays.size() - 1; i >= 0; --i) {
            auto* p = qobject_cast<TuiPopup*>(m_overlays.at(i).item);
            if (p && p->closeOnEscape()) {
                p->setOpen(false);
                return;
            }
            if (isModalOverlay(p))
                break;
        }
    }

    if (ev.key == tui::Tab && !(ev.modifiers & tui::Ctrl)) {
        if (ev.modifiers & tui::Shift) {
            focusPrevious();
            return;
        }
        bool itemAcceptsTab = m_focusedItem && m_focusedItem->acceptsTab();
        if (!itemAcceptsTab) {
            focusNext();
            return;
        }
    }

    bool handled = false;
    if (m_focusedItem) {
        TuiItem* before = m_focusedItem;
        TuiItem* target = m_focusedItem;
        const QScopedValueRollback guard(m_dispatchTarget, QPointer<TuiItem>(target));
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
            if (isModalOverlay(target))
                break;   // what it is declared in has nothing to do with it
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
}

// -----------------------------------------------------------------------------
// Focus management

void TuiScreenBase::requestFocus(TuiItem* item)
{
    if (canHaveFocus(item)) {
        setFocusedItem(item);
        m_revealFocused = m_focusedItem;    // also if it had it and was scrolled away
        scheduleRender();
        return;
    }
    const int modal = modalIndex();
    if (modal >= 0 && isShown(item) && overlayIndexOf(item) < modal) {
        m_overlays[modal].savedFocus = item;
        return;
    }
    m_focusWish = item;
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiScreenBase::focusPositionIn(TuiItem* item)
{
    if (!isInside(m_focusedItem, item))
        return -1;
    QVector<TuiItem*> items;
    collectFocusableItems(item, items);
    return items.indexOf(m_focusedItem) + 1;    // 0: `item` itself
}

// -----------------------------------------------------------------------------

void TuiScreenBase::focusPosition(TuiItem* item, int position)
{
    QVector<TuiItem*> items;
    if (item->focus())
        items.append(item);
    else
        --position;
    collectFocusableItems(item, items);
    if (items.isEmpty())
        return;
    TuiItem* to = items.at(qBound(0, position, int(items.size()) - 1));
    if (canHaveFocus(to))
        setFocusedItem(to);
}

// -----------------------------------------------------------------------------

QVector<TuiItem*> TuiScreenBase::focusScope()
{
    QVector<TuiItem*> items;
    const int modal = modalIndex();
    int first = overlayIndexOf(m_focusedItem);
    int last = first;
    if (first < modal)
        first = last = modal;      // nothing has the focus, or something behind it
    if (first < 0) {
        collectFocusableItems(this, items);
        first = 0;
        last = m_overlays.size() - 1;
    }
    for (int i = first; i <= last; ++i)
        if (TuiItem* overlay = m_overlays.at(i).item) {
            if (overlay->focus())
                items.append(overlay);
            collectFocusableItems(overlay, items);
        }
    return items;
}

// -----------------------------------------------------------------------------

void TuiScreenBase::focusNext()
{
    const QVector<TuiItem*> items = focusScope();
    if (items.isEmpty())
        return;

    int idx = items.indexOf(m_focusedItem);
    int next = (idx + 1) % items.size();
    setFocusedItem(items[next]);
}

// -----------------------------------------------------------------------------

void TuiScreenBase::focusPrevious()
{
    const QVector<TuiItem*> items = focusScope();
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
        if (!child->isVisible() || child->isOverlay())
            continue;
        if (child->focus())
            out.append(child);
        collectFocusableItems(child, out);
    }
}

// -----------------------------------------------------------------------------

TuiItem* TuiScreenBase::firstFocusable(TuiItem* root)
{
    if (root->focus() && root != this)
        return root;
    QVector<TuiItem*> items;
    collectFocusableItems(root, items);
    return items.isEmpty() ? nullptr : items.first();
}

// -----------------------------------------------------------------------------

void TuiScreenBase::setFocusedItem(TuiItem* item)
{
    if (item) {
        m_focusGranted = true;
        m_focusPlaceParent = nullptr;
    }
    if (m_focusedItem == item)
        return;
    const QPointer<TuiItem> before = m_focusedItem;
    m_focusedItem = item;
    m_revealFocused = item;
    if (before)
        before->setActiveFocusInternal(false);
    // Its handler may have moved the focus on.
    if (item && m_focusedItem == item)
        item->setActiveFocusInternal(true);
}

// -----------------------------------------------------------------------------

void TuiScreenBase::recoverFocus()
{
    if (TuiItem* wish = std::exchange(m_focusWish, nullptr)) {
        if (isShown(wish))
            requestFocus(wish);
    }
    if (canHaveFocus(m_focusedItem) || !m_focusGranted)
        return;

    // Where to look from: the outermost container that is hidden. With another page
    // in a Stack, that is the page, and the next one is beside it.
    TuiItem* parent = m_focusPlaceParent;
    int index = m_focusPlaceIndex;
    if (m_focusedItem) {
        const TuiItem* from = m_focusedItem;
        const TuiItem* it = from;
        for (; it && it != this; it = it->m_parentItem)
            if (!it->isVisible())
                from = it;
        if (it && from->m_parentItem) {
            parent = from->m_parentItem;
            index = parent->m_children.indexOf(from);
        }
    }
    m_focusPlaceParent = nullptr;
    TuiItem* next = nearestFocusable(parent, index);
    if (!next) {
        const QVector<TuiItem*> items = focusScope();
        next = items.isEmpty() ? nullptr : items.first();
    }
    // With none, the first that can have it later gets it.
    setFocusedItem(next);
}

// -----------------------------------------------------------------------------

TuiItem* TuiScreenBase::nearestFocusable(TuiItem* parent, int index)
{
    if (!isShown(parent))
        return nullptr;
    const auto usable = [this](TuiItem* child) -> TuiItem* {
        if (!child->isVisible() || child->isOverlay())
            return nullptr;
        TuiItem* item = firstFocusable(child);
        return canHaveFocus(item) ? item : nullptr;
    };
    while (parent) {
        const QVector<TuiItem*>& children = parent->m_children;
        for (int i = qMax(0, index); i < children.size(); ++i)
            if (TuiItem* item = usable(children.at(i)))
                return item;
        for (int i = qMin(index, int(children.size())) - 1; i >= 0; --i)
            if (TuiItem* item = usable(children.at(i)))
                return item;
        if (canHaveFocus(parent))
            return parent;
        TuiItem* outer = parent->m_parentItem;
        index = outer ? outer->m_children.indexOf(parent) : 0;
        parent = outer;
    }
    return nullptr;
}

// -----------------------------------------------------------------------------

// The cell of the screen where the content of the viewport `clip` has its (0, 0), as
// `clip` has its own position.
static QPoint contentOrigin(const TuiItem* clip)
{
    return QPoint(clip->x() + clip->contentOriginX() - clip->contentScrollX(),
                  clip->y() + clip->contentOriginY() - clip->contentScrollY());
}

// The cells of `clip` its content is seen in: without a border.
static QRect contentView(const TuiItem* clip)
{
    const int ox = clip->contentOriginX(), oy = clip->contentOriginY();
    return QRect(clip->x() + ox, clip->y() + oy, clip->width() - 2 * ox - clip->contentBarColumns(),
                 clip->height() - 2 * oy);
}

// -----------------------------------------------------------------------------

QPoint TuiScreenBase::surfaceOrigin(const TuiItem* item)
{
    QPoint origin;
    // An overlay is placed on the screen, whatever it is declared in.
    for (; item && !item->isOverlay(); item = item->m_parentItem)
        if (item->m_parentItem && item->m_parentItem->clipsChildren())
            origin += contentOrigin(item->m_parentItem);
    return origin;
}

// -----------------------------------------------------------------------------

// Compute an item's absolute screen rect (`screen`) and its viewport-clipped
// visible rect (`visible`).  Items inside a clipsChildren container live in
// that container's content space (origin 0,0); this walks up the clipping
// chain, mapping each level to the container's place and intersecting with what
// it shows.  Returns false when the item is scrolled/clipped entirely out of
// view, so directional focus navigation can skip targets the user can't see.
bool TuiScreenBase::itemScreenRects(const TuiItem* item, QRect& screen, QRect& visible)
{
    screen = visible = QRect(item->x(), item->y(), item->width(), item->height());
    for (; item && !item->isOverlay(); item = item->m_parentItem) {
        const TuiItem* clip = item->m_parentItem;
        if (!clip || !clip->clipsChildren())
            continue;
        const QPoint origin = contentOrigin(clip);
        screen.translate(origin);
        visible = visible.translated(origin).intersected(contentView(clip));
        if (visible.isEmpty())
            return false;
    }
    return true;
}

// -----------------------------------------------------------------------------

void TuiScreenBase::revealFocused()
{
    if (!m_revealFocused || !m_focusedItem)
        return;
    const TuiItem* item = m_focusedItem;
    QRect area(item->x(), item->y(), item->width(), item->height());
    for (; item && !item->isOverlay(); item = item->m_parentItem) {
        TuiItem* clip = item->m_parentItem;
        if (!clip || !clip->clipsChildren())
            continue;
        const QPointer<TuiItem> guard(clip);
        clip->reveal(area);
        if (!guard)
            return;     // a handler of the scrolling
        area.translate(contentOrigin(clip));
        area = area.intersected(contentView(clip));
    }
}

// -----------------------------------------------------------------------------

void TuiScreenBase::focusInDirection(Direction dir)
{
    if (!m_focusedItem)
        return;

    const QVector<TuiItem*> items = focusScope();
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
    m_focusWish = nullptr;
    const int modal = modalIndex();
    if (TuiItem* first = firstFocusable(modal < 0 ? this : m_overlays.at(modal).item))
        setFocusedItem(first);
    m_revealFocused = false;    // a document starts at its top
}

// -----------------------------------------------------------------------------

QObject* TuiScreenBase::createItem(QQmlComponent* component, const QVariantMap& properties,
                                   const QJSValue& prepare, const QJSValue& gone)
{
    if (!component)
        return nullptr;
    const QPointer<QObject> object = component->beginCreate(tui::contextFor(component, this));
    if (!object)
        return nullptr;
    // As with createObject(): a script may destroy() it, its parent keeps it.
    QQmlEngine::setObjectOwnership(object, QQmlEngine::JavaScriptOwnership);
    if (auto* item = qobject_cast<TuiItem*>(object.data()))
        adopt(item);
    else
        object->setParent(this);
    component->setInitialProperties(object, properties);
    if (prepare.isCallable())
        prepare.call({ qjsEngine(this)->toScriptValue(object.data()) });
    component->completeCreate();
    if (component->isError()) {          // a required property has no value
        delete object;
        return nullptr;
    }
    if (object && gone.isCallable())
        connect(object, &QObject::destroyed, this, [gone] { gone.call(); });
    return object;
}

// -----------------------------------------------------------------------------
// Console redirect

void TuiScreenBase::captureMessages()
{
    const QMutexLocker lock(consoleMutex());
    s_consoleScreen = this;
    static bool s_installed = false;
    if (std::exchange(s_installed, true))
        return;
    s_previousHandler = qInstallMessageHandler(tuiMessageHandler);
    // Set by QoreLog, which we do not link, when it installs its handler. One that comes
    // later is on top of ours and has the message already when it gets here.
    s_recordOnly = qApp->property("logRecordOnly").value<QtMessageHandler>();
}

// -----------------------------------------------------------------------------

void TuiScreenBase::tuiMessageHandler(QtMsgType type,
                                      const QMessageLogContext& ctx,
                                      const QString& msg)
{
    thread_local bool t_inHandler = false;
    QMutexLocker lock(consoleMutex());
    if (t_inHandler || !s_consoleScreen) {
        const QtMessageHandler previous = s_previousHandler;
        lock.unlock();
        if (previous)
            previous(type, ctx, msg);
        return;
    }
    // Without the lock: a backend of the logger may take its time.
    if (const QtMessageHandler record = s_recordOnly) {
        lock.unlock();
        record(type, ctx, msg);
        lock.relock();
        if (!s_consoleScreen)
            return;
    }
    const QScopedValueRollback<bool> inside(t_inHandler, true);

    // A slot of the InlineRegion, by name to avoid a hard dependency from the base. From
    // another thread it is queued.
    QString routed = msg;
    if (type == QtWarningMsg)
        routed = QStringLiteral("warn: ") + msg;
    else if (type == QtCriticalMsg || type == QtFatalMsg)
        routed = QStringLiteral("error: ") + msg;
    QMetaObject::invokeMethod(s_consoleScreen, "log", Q_ARG(QString, routed));
}

// -----------------------------------------------------------------------------
// Mouse dispatch

TuiItem* TuiScreenBase::itemAt(QPoint pos, TuiItem* root)
{
    for (int i = root->childCount() - 1; i >= 0; --i) {
        TuiItem* child = root->childAt(i);
        if (!child->isVisible() || child->isOverlay()
            || !QRect(child->x(), child->y(), child->width(), child->height()).contains(pos))
            continue;
        TuiItem* deeper = nullptr;
        if (!child->clipsChildren())
            deeper = itemAt(pos, child);
        else if (contentView(child).contains(pos))
            deeper = itemAt(pos - contentOrigin(child), child);
        if (deeper)
            return deeper;
        if (child->effectiveMouseEnabled())
            return child;
    }
    return nullptr;
}

// -----------------------------------------------------------------------------

TuiItem* TuiScreenBase::mouseTarget(const tui::MouseEvent& mev)
{
    const QPoint pos(mev.col, mev.row);
    const auto in = [pos, this](TuiItem* root) -> TuiItem* {
        TuiItem* item = itemAt(pos, root);
        return !item && root->effectiveMouseEnabled() ? root : item;
    };
    for (int i = m_overlays.size() - 1; i >= 0; --i) {
        TuiItem* overlay = m_overlays.at(i).item;
        if (!overlay || !overlay->isVisible())
            continue;
        // Also if it takes no mouse events: what is behind it cannot be seen.
        if (QRect(overlay->x(), overlay->y(), overlay->width(), overlay->height()).contains(pos))
            return in(overlay);
        // The background of a modal one: nobody gets it.
        if (isModalOverlay(overlay)) {
            auto* p = qobject_cast<TuiPopup*>(overlay);
            if (mev.action == tui::MousePress && p->closeOnClickOutside())
                p->setOpen(false);
            return nullptr;
        }
        // One that is not modal goes too, and the press counts for what was hit.
        if (auto* p = qobject_cast<TuiPopup*>(overlay);
            p && mev.action == tui::MousePress && p->closeOnClickOutside()) {
            p->setOpen(false);
            i = qMin(i, int(m_overlays.size()));    // a handler may have closed others
        }
    }
    return in(this);
}

// -----------------------------------------------------------------------------

void TuiScreenBase::focusOnClick(TuiItem* item, const TuiItem* before)
{
    // The one that was hit, if it left the click to an item around it.
    TuiItem* hit = m_dispatchTarget;
    while (hit && hit != item && !hit->focus())
        hit = hit->m_parentItem;
    TuiItem* focusable = firstFocusable(hit ? hit : item);
    if (!focusable || !isShown(focusable))
        return;
    // Beside the items of a container that has the focus already: it stays.
    if (focusable != item && focusable != hit && isInside(m_focusedItem, item))
        return;
    // The handler of the click may have moved the focus itself. If it opened a
    // dialog, this is where the focus comes back to.
    if (m_focusedItem == before || !canHaveFocus(focusable)) {
        requestFocus(focusable);
        m_revealFocused = false;    // it stays under the mouse
    }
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
    ev->m_modifiers  = mev.modifiers;
    ev->m_wheelDelta = (mev.action == tui::MouseScrollUp)   ?  1 :
                       (mev.action == tui::MouseScrollDown) ? -1 : 0;

    // Press grabs the accepting item; subsequent move/release route to it
    // until release clears the grab, mirroring Qt's implicit grab.
    TuiItem* target = nullptr;
    if (m_mouseGrabber &&
        (mev.action == tui::MouseRelease || mev.action == tui::MouseMove))
        target = m_mouseGrabber;
    else
        target = mouseTarget(mev);

    const QPointer<TuiItem> before = m_focusedItem;
    QPointer<TuiItem> cur = target;
    const QScopedValueRollback guard(m_dispatchTarget, QPointer<TuiItem>(target));
    while (cur) {
        // In the target's own terms, as its x and y.
        const QPoint origin = surfaceOrigin(cur);
        ev->m_x = mev.col - origin.x();
        ev->m_y = mev.row - origin.y();
        ev->m_accepted = true;
        dispatchByAction(cur, ev, mev.action);
        if (!cur)
            break;

        if (ev->m_accepted) {
            if (mev.action == tui::MousePress && isShown(cur)) {
                m_mouseGrabber = cur;
                // Click-to-focus: if the accepting item or one of its
                // descendants is focusable, give it focus.
                focusOnClick(cur, before);
            } else if (mev.action == tui::MouseRelease) {
                m_mouseGrabber = nullptr;
            }
            return;
        }

        // Bubble to next mouseEnabled ancestor, but not out of a modal overlay.
        TuiItem* next = cur;
        do {
            next = isModalOverlay(next) ? nullptr : qobject_cast<TuiItem*>(next->parent());
        } while (next && !next->effectiveMouseEnabled());
        cur = next;
    }

    if (mev.action == tui::MouseRelease)
        m_mouseGrabber = nullptr;
}
