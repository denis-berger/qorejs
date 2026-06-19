#pragma once

#include "tui-item.h"
#include "tui/input/key-parser.h"
#include "tui/render/ansi-emitter.h"
#include "tui/render/cell-buffer.h"

#include <memory>

#include <QPointer>
#include <QSocketNotifier>
#include <QTimer>

class RawMode;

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

public:
    // App-wide mouse policy.  Drives terminal tracking (coupled: on for
    // Explicit/Implicit, off for None) and the default for items whose
    // mouseEnabled is "inherit": Implicit -> participate, Explicit/None -> not.
    // Defaults to None so apps that don't use the mouse never grab it
    // (matching the pre-v0.9 default of no tracking).
    enum MouseMode { Explicit, Implicit, None };
    Q_ENUM(MouseMode)

    explicit TuiScreenBase(QObject* parent = nullptr);
    ~TuiScreenBase() override;

    void scheduleRender();

    Q_INVOKABLE QString inspect() const;
    Q_INVOKABLE QString lastOutputString() const;

    int  lastKey() const { return m_lastKey; }
    int  lastModifiers() const { return m_lastModifiers; }
    QString lastText() const { return m_lastText; }

    bool diffEnabled() const { return m_diffEnabled; }
    void setDiffEnabled(bool v);

    int columns() const { return m_columns; }
    int rows() const { return m_rows; }

    bool hardwareCursor() const { return m_hardwareCursor; }
    void setHardwareCursor(bool v);

    MouseMode mouseMode() const { return m_mouseMode; }
    void setMouseMode(MouseMode m);

    void requestFocus(TuiItem* item);
    void focusNext();
    void focusPrevious();

    TuiItem* focusedItem() const { return m_focusedItem; }

    // Overlay (Popup) registration.  An open overlay floats above the tree:
    // it is painted last, captures focus, and — when modal — scopes key/mouse
    // dispatch to its subtree.  addOverlay saves the current focus and moves
    // it into the overlay; removeOverlay restores the saved focus.
    void addOverlay(TuiItem* overlay);
    void removeOverlay(TuiItem* overlay);

    // Whether this root supports floating overlays.  Fullscreen Screen: yes;
    // InlineRegion: no (there is no room above the live region to draw into).
    virtual bool overlaysSupported() const { return true; }

    static TuiScreenBase* active() { return s_active; }

signals:
    void keyPressed(int key, const QString& text);
    void interrupted();
    void resized();
    void columnsChanged();
    void rowsChanged();
    void lastKeyChanged();
    void lastModifiersChanged();
    void lastTextChanged();
    void diffEnabledChanged();
    void hardwareCursorChanged();
    void mouseModeChanged();

protected:
    void initTerminal(bool altScreen);
    void grantInitialFocus();
    void paintTree(TuiItem* item);
    // Paint the open overlays on top of the already-rendered tree: optional
    // background dim, an opaque panel fill per overlay, then its subtree.
    void paintOverlays();
    void applyAttachedPropsTree(TuiItem* item);

    // The subtree that focus traversal and (when modal) input dispatch are
    // scoped to: the topmost open overlay if any, else the whole screen.
    TuiItem* activeScopeRoot() const;
    // The topmost open overlay if it is modal, else nullptr.
    TuiItem* topModalOverlay() const;

    virtual void doRender() = 0;
    virtual void onSigwinch();

    // Append this frame's cursor-control sequence to `out`: either CUP +
    // DECSCUSR shape + show for the focused text widget, or hide.  `startRow`
    // is the emitter's 1-based row of buffer row 0 (1 fullscreen; computed for
    // inline).  Always appends exactly one branch so stale cursors don't linger.
    void appendCursorSequence(QByteArray& out, int startRow) const;

    void dispatchMouseEvent(const tui::MouseEvent& ev);
    TuiItem* itemAt(int col, int row, TuiItem* root);

    std::unique_ptr<RawMode>     m_rawMode;
    tui::CellBuffer              m_buffer;
    tui::CellBuffer              m_frontBuffer;
    tui::ColorTier               m_tier = tui::ColorTier::Ansi16;
    bool                         m_diffEnabled = true;
    bool                         m_hardwareCursor = true;
    MouseMode                    m_mouseMode = None;
    bool                         m_renderPending = false;
    // False until the first doRender() completes.  The first frame emits
    // resized() unconditionally so data bindings to columns/rows (whose
    // NOTIFY is resized) update from their initial 0 to the real size.
    bool                         m_everRendered = false;
    QSocketNotifier*             m_stdinNotifier = nullptr;
    int                          m_columns = 0;
    int                          m_rows = 0;
    QSocketNotifier*             m_sigwinchNotifier = nullptr;
    tui::KeyParser               m_keyParser;
    QByteArray                   m_lastOutput;
    QTimer*                      m_escapeTimer = nullptr;
    TuiItem*                     m_focusedItem = nullptr;
    int                          m_lastKey = 0;
    int                          m_lastModifiers = 0;
    QString                      m_lastText;
    bool                         m_dispatching = false;
    TuiMouseEvent*               m_mouseEvent = nullptr;
    TuiItem*                     m_mouseGrabber = nullptr;
    QVector<TuiItem*>            m_overlays;            // open overlays, z-order
    QVector<QPointer<TuiItem>>   m_overlaySavedFocus;  // focus to restore on close

    static TuiScreenBase*        s_active;
    static int                   s_sigwinchPipe[2];
    static void                  sigwinchHandler(int);

    static QtMessageHandler      s_previousHandler;

    static void tuiMessageHandler(QtMsgType type,
                                  const QMessageLogContext& ctx,
                                  const QString& msg);

private:
    enum class Direction { Up, Down, Left, Right };

    void onStdinReady();
    void onEscapeTimeout();
    void dispatchKeyEvent(const tui::KeyEvent& ev);
    void collectFocusableItems(TuiItem* root, QVector<TuiItem*>& out);
    void setFocusedItem(TuiItem* item);

    // Move focus to the nearest focusable neighbour of the currently focused
    // item in the given direction.  Invoked when an unmodified arrow key
    // reaches the screen unhandled.  No-op if there is no candidate.
    void focusInDirection(Direction dir);
};
