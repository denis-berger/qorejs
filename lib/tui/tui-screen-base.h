#pragma once

#include "tui-item.h"
#include "tui/terminal/tui-terminal.h"   // TuiTerminal, TuiCursorInfo, TuiTerminalConfig

#include <QPointer>
#include <QSet>
#include <QTimer>

class TuiScreenBase : public TuiItem {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(int lastKey READ lastKey NOTIFY lastKeyChanged)
    Q_PROPERTY(int lastModifiers READ lastModifiers NOTIFY lastModifiersChanged)
    Q_PROPERTY(QString lastText READ lastText NOTIFY lastTextChanged)
    Q_PROPERTY(bool diffEnabled READ diffEnabled WRITE setDiffEnabled NOTIFY diffEnabledChanged)
    Q_PROPERTY(int columns READ columns NOTIFY columnsChanged)
    Q_PROPERTY(int rows READ rows NOTIFY rowsChanged)
    Q_PROPERTY(bool hardwareCursor READ hardwareCursor WRITE setHardwareCursor NOTIFY hardwareCursorChanged)
    Q_PROPERTY(MouseMode mouseMode READ mouseMode WRITE setMouseMode NOTIFY mouseModeChanged)
    // Default true: Ctrl-C is intercepted (emits `interrupted`, the host quits).
    // False: Ctrl-C is delivered to the focused item as a normal key — for a
    // Screen hosting a Terminal emulator bound to a device shell, so 0x03 can be
    // forwarded to the device instead of ending the host.
    Q_PROPERTY(bool interceptCtrlC READ interceptCtrlC WRITE setInterceptCtrlC NOTIFY interceptCtrlCChanged)
    // Default true: an intercepted Ctrl-C at the controlling terminal ends the process
    // after `interrupted`. False: the handler of `interrupted` decides (a prompt that
    // drops the typed line, a host that closes a modal).
    Q_PROPERTY(bool quitOnInterrupt READ quitOnInterrupt WRITE setQuitOnInterrupt NOTIFY quitOnInterruptChanged)

    // Host-supplied transport (§7.4): a connected QIODevice (a Qore.Network
    // QTcpSocket/QSslSocket) the Screen wraps in a StreamTty at completion. Set
    // via QML before the Screen completes; the ctor's stand-in tty is swapped
    // out in initTerminal so all rendering + input flows over the device. Lets a
    // host drive a Screen over a socket without the QML element knowing
    // transports exist. Null = the normal Local/Headless/Buffer auto-select.
    Q_PROPERTY(QObject* ttyDevice READ ttyDevice WRITE setTtyDevice NOTIFY ttyDeviceChanged)
    // The wire protocol the wrapped ttyDevice speaks: "auto" (default — the
    // FIRST inbound byte decides: IAC means a stock telnet client, anything
    // else the §7.1 framed qorejs protocol), or an explicit "stream" /
    // "telnet" to skip the sniff. Host-knob, set beside ttyDevice as an
    // initial property. A device may name its own in a property ttyProtocol
    // (the one of Wui's Terminal does), which "auto" then takes.
    Q_PROPERTY(QString ttyProtocol READ ttyProtocol WRITE setTtyProtocol NOTIFY ttyProtocolChanged)

public:
    // App-wide mouse policy.  Drives terminal tracking (coupled: on for
    // Explicit/Implicit, off for None) and the default for items whose
    // mouseEnabled is "inherit": Implicit -> participate, Explicit/None -> not.
    // Defaults to None so apps that don't use the mouse never grab it
    // (matching the pre-v0.9 default of no tracking).
    enum MouseMode { Explicit, Implicit, None };
    Q_ENUM(MouseMode)

    // `placement` selects the TuiTerminal config (Fullscreen for TuiScreen,
    // InlineBottom for TuiInlineRegion). Only the two QML-exposed subclasses
    // are constructed; they pass their placement up. Base is QML_ANONYMOUS.
    explicit TuiScreenBase(TuiTerminalConfig::Placement placement,
                            QObject* parent = nullptr);
    ~TuiScreenBase() override;

    void scheduleRender();

    Q_INVOKABLE QString inspect() const;
    Q_INVOKABLE QString lastOutputString() const;

    // Test hooks forwarding to the terminal's reverse-direction surface
    // (BufferAnsiTty: sendInput/sendResize/capturedOutput). No-ops unless the
    // ctor selected BufferAnsiTty (QOREJS_TTY=buffer); let a QML fixture
    // script keystrokes/resizes and read captured frames headless, no PTY.
    Q_INVOKABLE void ttySendInput(const QString& text);
    Q_INVOKABLE void ttyResize(int cols, int rows);
    Q_INVOKABLE QString ttyCapturedOutput() const;

    int  lastKey() const { return m_lastKey; }
    int  lastModifiers() const { return m_lastModifiers; }
    QString lastText() const { return m_lastText; }

    bool diffEnabled() const;
    void setDiffEnabled(bool v);

    int columns() const { return m_columns; }
    int rows() const { return m_rows; }

    bool hardwareCursor() const { return m_hardwareCursor; }
    void setHardwareCursor(bool v);

    MouseMode mouseMode() const { return m_mouseMode; }
    void setMouseMode(MouseMode m);

    bool interceptCtrlC() const { return m_interceptCtrlC; }
    void setInterceptCtrlC(bool v);

    bool quitOnInterrupt() const { return m_quitOnInterrupt; }
    void setQuitOnInterrupt(bool v);

    QObject* ttyDevice() const { return m_ttyDevice; }
    void setTtyDevice(QObject* d);
    QString ttyProtocol() const { return m_ttyProtocol; }
    void setTtyProtocol(const QString& p);

    // Give `item` the focus. One behind a modal overlay gets it when that closes,
    // and one that is not shown only if the next frame shows it.
    void requestFocus(TuiItem* item);
    // For a Repeater that makes its delegates anew: which of the focusable items in
    // `item` has the focus (-1: none), and to give it to that one in another.
    int  focusPositionIn(TuiItem* item);
    void focusPosition(TuiItem* item, int position);
    void focusNext();
    void focusPrevious();

    // Focus the first focusable item in tree order (skipping hidden subtrees).
    // Run at componentComplete, and again by a host that swapped the visible
    // subtree at runtime — an item created dynamically has no screen yet when
    // its `focus: true` is applied, so nothing requested focus on its behalf.
    Q_INVOKABLE void grantInitialFocus();

    // An item of `component` in this screen, for a host that shows a document. Other than
    // with createObject() it is in the screen already when its Component.onCompleted runs,
    // and `prepare(item)` has run before that: what it emits there is heard. `gone()` is
    // called when the item is destroyed, by whom ever. null when it cannot be made; why is in
    // component.errorString().
    Q_INVOKABLE QObject* createItem(QQmlComponent* component, const QVariantMap& properties,
                                    const QJSValue& prepare = QJSValue(),
                                    const QJSValue& gone = QJSValue());

    TuiItem* focusedItem() const { return m_focusedItem; }

    // Overlay (Popup) registration.  An open overlay floats above the tree:
    // it is painted last, takes the focus if it can use it, and — when modal —
    // keeps all keys and the mouse to its subtree.  addOverlay saves the current
    // focus; removeOverlay restores it.  Only what is really on the screen is
    // registered: an open Popup in a hidden container has to wait (syncOverlays).
    void addOverlay(TuiItem* overlay);
    void removeOverlay(TuiItem* overlay);

    // Whether a key or mouse handler of `item`, or of something in it, runs now.
    bool isDispatchingTo(const TuiItem* item) const;

    // `item` goes, with all that is in it (from ~TuiItem, with its tree intact), or
    // leaves its place at `index` in `parent`: the focus may have to move.
    void itemDestroyed(TuiItem* item);
    void itemUnlinked(TuiItem* item, TuiItem* parent, int index);

    // Draw `item` and what is in it into `buf`, without the overlays there. The one
    // way to do it: the content of a viewport is drawn with this too.
    static void paintTree(TuiItem* item, tui::CellBuffer& buf, tui::ColorTier tier);

    // From within a layout pass: something depends on its result, lay out again.
    void layoutAgain() { m_layoutAgain = true; }

    // Whether this root supports floating overlays.  A terminal capability
    // (§5), not a subclass trait: it follows the CURRENT placement, so an
    // InlineRegion that has flipped to fullscreen for a modal can float a
    // Popup, and flips back to refusing one when the region returns.
    bool overlaysSupported() const;

    // Resolve the focused item's hardware-cursor state into the struct the
    // terminal consumes. {visible=false} when no text widget holds focus.
    TuiCursorInfo cursorInfoForFocused() const;

signals:
    void keyPressed(int key, const QString& text);
    void interrupted();
    void resized();
    void closed();            // tty endpoint dropped (StreamTty readChannelFinished)
    void columnsChanged();
    void rowsChanged();
    void lastKeyChanged();
    void lastModifiersChanged();
    void lastTextChanged();
    void diffEnabledChanged();
    void hardwareCursorChanged();
    void mouseModeChanged();
    void interceptCtrlCChanged();
    void quitOnInterruptChanged();
    void ttyDeviceChanged();
    void ttyProtocolChanged();

protected:
    void initTerminal(bool altScreen);
    // Paint the open overlays on top of the already-rendered tree: optional
    // background dim, an opaque panel fill per overlay, then its subtree.
    void paintOverlays(tui::CellBuffer& buf, tui::ColorTier tier);
    void applyAttachedPropsTree(TuiItem* item);

    // An open overlay, and who had the focus before it.
    struct Overlay {
        QPointer<TuiItem> item;
        QPointer<TuiItem> savedFocus;
    };
    // Index in m_overlays: of the overlay that `item` is in (-1: none, it is in the
    // background), and of the topmost modal one (-1: none). What is below that one
    // gets no input.
    int  overlayIndexOf(const TuiItem* item) const;
    int  modalIndex() const;
    bool isModalOverlay(const TuiItem* item) const;
    // Scroll the viewports around the item that has got the focus so that it is seen.
    void revealFocused();
    // Whether `item` is in the tree and everything around it is visible.
    bool isShown(const TuiItem* item) const;
    // Shown, focusable, and not behind a modal overlay.
    bool canHaveFocus(const TuiItem* item) const;
    // Bring m_overlays in line with the open Popups in the tree.
    void syncOverlays();

    // The single render path for both placements. Subclasses no longer
    // override it; placement variation is via prepareRegion() (InlineRegion
    // clamps regionHeight) and overlaysSupported() (Fullscreen paints overlays).
    void doRender();
    // Let a placement adjust its region from the fresh term size before the back
    // buffer is sized. Fullscreen no-op (region == term); InlineRegion clamps
    // regionHeight to termRows-1 and pushes it to the terminal.
    virtual void prepareRegion(int termRows);
    virtual void onSigwinch();

    // Everything between "sizes may have changed" and "the items know theirs".
    void layoutTree();

    void dispatchMouseEvent(const tui::MouseEvent& ev);
    // The item for a mouse event at a cell of the screen. Null if none may have it.
    TuiItem* mouseTarget(const tui::MouseEvent& ev);
    // The deepest item in `root` that takes mouse events, at `pos` as its children
    // have their positions.
    TuiItem* itemAt(QPoint pos, TuiItem* root);
    void focusOnClick(TuiItem* item, const TuiItem* before);
    // Positions of what is in a viewport are relative to its content. The cell of
    // the screen where (0, 0) is for `item`.
    static QPoint surfaceOrigin(const TuiItem* item);
    static bool itemScreenRects(const TuiItem* item, QRect& screen, QRect& visible);
    // Tell the terminal to report the mouse, or to stop, if it does not know yet.
    void syncMouseTracking();

    // The cell-display layer: owns the tty, front/back cell buffers, the
    // KeyParser + escape timer, and the cells->ANSI pipeline. Built in the
    // ctor (the tty is selected up front so QML property setters like
    // setMouseMode, fired before componentComplete, see a valid endpoint).
    TuiTerminal*                 m_terminal = nullptr;

    bool                         m_hardwareCursor = true;
    MouseMode                    m_mouseMode = None;
    bool                         m_mouseReported = false;   // the terminal was told
    bool                         m_interceptCtrlC = true;
    bool                         m_quitOnInterrupt = true;
    QPointer<QObject>            m_ttyDevice;        // host-supplied transport (set pre-complete)
    QString                      m_ttyProtocol;      // "stream" (default) | "telnet"
    bool                         m_initDone = false; // initTerminal finished (tty is live)
    bool                         m_renderPending = false;
    // False until the first doRender() completes.  The first frame emits
    // resized()/columnsChanged()/rowsChanged() unconditionally so bindings
    // update from their initial 0 to the real size.  (The terminal keeps its
    // own everRendered that gates present()'s force flag; this one drives the
    // notify logic — a different concern, kept separate deliberately.)
    bool                         m_everRendered = false;
    int                          m_columns = 0;
    int                          m_rows = 0;
    QPointer<TuiItem>            m_focusedItem;
    // Once an item had the focus, one always has it if any can (recoverFocus).
    bool                         m_focusGranted = false;
    QPointer<TuiItem>            m_focusWish;    // asked for it when it was not shown
    bool                         m_revealFocused = false;    // in the next frame
    // Where the focused item was, if it left the tree or was destroyed.
    QPointer<TuiItem>            m_focusPlaceParent;
    int                          m_focusPlaceIndex = 0;
    int                          m_lastKey = 0;
    int                          m_lastModifiers = 0;
    QString                      m_lastText;
    bool                         m_dispatching = false;
    QPointer<TuiItem>            m_dispatchTarget;      // whose handler runs
    TuiMouseEvent*               m_mouseEvent = nullptr;
    QPointer<TuiItem>            m_mouseGrabber;
    QVector<Overlay>             m_overlays;            // z-order
    bool                         m_layoutAgain = false;
    bool                         m_unsettledWarned = false;

    // The set of successfully-initialized live screens (was a single s_active
    // pointer — §6). N screens coexist on one event loop; at most one owns the
    // controlling terminal (the relaxed guard in initTerminal). Membership ==
    // initTerminal succeeded; used only by the guard now (init-success is read
    // per-instance via m_initDone; console redirect targets s_consoleScreen).
    static QSet<TuiScreenBase*>  s_screens;

    // Makes this screen the one that shows the messages of the process (console.log ->
    // log()). Only the local controlling-terminal InlineRegion does; remote/StreamTty
    // screens do not seize the process-global handler (§6). The destructor ends it.
    void captureMessages();

private:
    static TuiScreenBase*        s_consoleScreen;

    static QtMessageHandler      s_previousHandler;
    // The logger among the handlers before ours, without its way to the terminal.
    static QtMessageHandler      s_recordOnly;

    static void tuiMessageHandler(QtMsgType type,
                                  const QMessageLogContext& ctx,
                                  const QString& msg);

    enum class Direction { Up, Down, Left, Right };

    void dispatchKeyEvent(const tui::KeyEvent& ev);
    // The focusable items in `root`, in tree order, without those in overlays.
    void collectFocusableItems(TuiItem* root, QVector<TuiItem*>& out);
    TuiItem* firstFocusable(TuiItem* root);    // `root` itself too
    // What Tab and the arrows go through: the overlay that has the focus or, from
    // the background, that and the overlays.
    QVector<TuiItem*> focusScope();
    void setFocusedItem(TuiItem* item);
    // Before a frame and a key: if the item with the focus is hidden, gone or not
    // focusable any more, the nearest that can have it gets it.
    void recoverFocus();
    TuiItem* nearestFocusable(TuiItem* parent, int index);

    // Move focus to the nearest focusable neighbour of the currently focused
    // item in the given direction.  Invoked when an unmodified arrow key
    // reaches the screen unhandled.  No-op if there is no candidate.
    void focusInDirection(Direction dir);
};
