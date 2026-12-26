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
    // initial property.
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

    QObject* ttyDevice() const { return m_ttyDevice; }
    void setTtyDevice(QObject* d);
    QString ttyProtocol() const { return m_ttyProtocol; }
    void setTtyProtocol(const QString& p);

    void requestFocus(TuiItem* item);
    void focusNext();
    void focusPrevious();

    // Focus the first focusable item in tree order (skipping hidden subtrees).
    // Run at componentComplete, and again by a host that swapped the visible
    // subtree at runtime — an item created dynamically has no screen yet when
    // its `focus: true` is applied, so nothing requested focus on its behalf.
    Q_INVOKABLE void grantInitialFocus();

    TuiItem* focusedItem() const { return m_focusedItem; }

    // Overlay (Popup) registration.  An open overlay floats above the tree:
    // it is painted last, captures focus, and — when modal — scopes key/mouse
    // dispatch to its subtree.  addOverlay saves the current focus and moves
    // it into the overlay; removeOverlay restores the saved focus.
    void addOverlay(TuiItem* overlay);
    void removeOverlay(TuiItem* overlay);

    // Whether a key or mouse handler of `item`, or of something in it, runs now.
    bool isDispatchingTo(const TuiItem* item) const;

    // Drop every raw pointer this screen holds to `item`.  Called from
    // ~TuiItem: m_focusedItem/m_mouseGrabber are raw (the overlay saved-focus
    // vector is QPointer and self-nulls), so destroying a focused or
    // mouse-grabbing item — which is exactly what a dynamically created modal
    // does on teardown — otherwise leaves the next key/mouse dispatch
    // dereferencing freed memory.
    void itemDestroyed(TuiItem* item);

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
    void ttyDeviceChanged();
    void ttyProtocolChanged();

protected:
    void initTerminal(bool altScreen);
    // Paint the item subtree into `buf`. (The buffer + tier live in the
    // terminal now; passed explicitly so paintTree has no implicit member
    // dependency and the recursive call threads them down.)
    void paintTree(TuiItem* item, tui::CellBuffer& buf, tui::ColorTier tier);
    // Paint the open overlays on top of the already-rendered tree: optional
    // background dim, an opaque panel fill per overlay, then its subtree.
    void paintOverlays(tui::CellBuffer& buf, tui::ColorTier tier);
    void applyAttachedPropsTree(TuiItem* item);

    // The subtree that focus traversal and (when modal) input dispatch are
    // scoped to: the topmost open overlay if any, else the whole screen.
    TuiItem* activeScopeRoot() const;
    // The topmost open overlay if it is modal, else nullptr.
    TuiItem* topModalOverlay() const;

    // The single render path for both placements. Subclasses no longer
    // override it; placement variation is via prepareRegion() (InlineRegion
    // clamps regionHeight) and overlaysSupported() (Fullscreen paints overlays).
    void doRender();
    // Let a placement adjust its region from the fresh term size before the back
    // buffer is sized. Fullscreen no-op (region == term); InlineRegion clamps
    // regionHeight to termRows-1 and pushes it to the terminal.
    virtual void prepareRegion(int termRows);
    virtual void onSigwinch();

    void dispatchMouseEvent(const tui::MouseEvent& ev);
    TuiItem* itemAt(int col, int row, TuiItem* root);

    // The cell-display layer: owns the tty, front/back cell buffers, the
    // KeyParser + escape timer, and the cells->ANSI pipeline. Built in the
    // ctor (the tty is selected up front so QML property setters like
    // setMouseMode, fired before componentComplete, see a valid endpoint).
    TuiTerminal*                 m_terminal = nullptr;

    bool                         m_hardwareCursor = true;
    MouseMode                    m_mouseMode = None;
    bool                         m_interceptCtrlC = true;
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
    TuiItem*                     m_focusedItem = nullptr;
    int                          m_lastKey = 0;
    int                          m_lastModifiers = 0;
    QString                      m_lastText;
    bool                         m_dispatching = false;
    QPointer<TuiItem>            m_dispatchTarget;      // whose handler runs
    TuiMouseEvent*               m_mouseEvent = nullptr;
    TuiItem*                     m_mouseGrabber = nullptr;
    QVector<TuiItem*>            m_overlays;            // open overlays, z-order
    QVector<QPointer<TuiItem>>   m_overlaySavedFocus;  // focus to restore on close

    // The set of successfully-initialized live screens (was a single s_active
    // pointer — §6). N screens coexist on one event loop; at most one owns the
    // controlling terminal (the relaxed guard in initTerminal). Membership ==
    // initTerminal succeeded; used only by the guard now (init-success is read
    // per-instance via m_initDone; console redirect targets s_consoleScreen).
    static QSet<TuiScreenBase*>  s_screens;

    // The one screen capturing qInstallMessageHandler (console.log -> log()).
    // Only the local controlling-terminal InlineRegion installs it; remote/
    // StreamTty screens do not seize the process-global handler (§6).
    static TuiScreenBase*        s_consoleScreen;

    static QtMessageHandler      s_previousHandler;

    static void tuiMessageHandler(QtMsgType type,
                                  const QMessageLogContext& ctx,
                                  const QString& msg);

private:
    enum class Direction { Up, Down, Left, Right };

    void dispatchKeyEvent(const tui::KeyEvent& ev);
    void collectFocusableItems(TuiItem* root, QVector<TuiItem*>& out);
    void setFocusedItem(TuiItem* item);

    // Move focus to the nearest focusable neighbour of the currently focused
    // item in the given direction.  Invoked when an unmodified arrow key
    // reaches the screen unhandled.  No-op if there is no candidate.
    void focusInDirection(Direction dir);
};
