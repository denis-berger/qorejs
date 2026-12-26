#pragma once

#include <QJSValue>
#include <QObject>
#include <QPointer>
#include <QQmlListProperty>
#include <QQmlParserStatus>
#include <QtQmlIntegration>
#include <QVariant>
#include <QVector>

#include <yoga/Yoga.h>

#include <QChildEvent>
#include <QRect>

#include <optional>

#include "tui-attached.h"  // TuiAttached::Justify/Align/FlexDirection/Wrap enums
#include "tui-painter.h"
#include "tui-skin.h"
#include "tui-style.h"
#include "tui-theme.h"
#include "render/cell-buffer.h"  // CellBuffer::BorderGlyphs (resolvedBorderGlyphs)

namespace tui {
class CellBuffer;
enum class ColorTier;
struct KeyEvent;   // input/key.h — passed by const-ref to keyEvent()

// Clamp a content-derived measure extent to the space the layout offers, on
// either axis — a measure func must honor Yoga's AtMost/Exactly mode, not
// report full content size unconditionally.  This bounds a scroll/clip widget
// (List/SelectionList/Table/Tree/TextEdit) to its viewport so it scrolls/clips
// internally (via its own scrollOffset) instead of overflowing the screen.
// When the parent is unbounded (Undefined mode) the natural extent is kept, so
// content still sizes to exactly its rows/width.
//
// The cap is one-directional: it only ever *reduces* the reported extent (when
// natural > avail), never forces it up to `avail`. That is correct for AtMost
// (a bounded viewport) and harmless for Exactly — Yoga re-bounds an Exactly
// result to `avail` itself. Letting a filling widget *shrink* to share space
// with a sibling is scrollMeasureSize()'s job (it reports 0 on a flex-filled
// axis so flex owns it), not this cap's — clampMeasure only bounds, never grows.
inline float clampMeasure(float natural, float avail, YGMeasureMode mode)
{
    if (mode != YGMeasureModeUndefined && avail >= 0 && natural > avail)
        return avail;
    return natural;
}

// The layout's offered space on both axes, exactly as Yoga hands it to a
// measure func. Bundled so the per-widget measure callbacks (List/
// SelectionList/Table/Tree/TextEdit) forward one value and share
// clampMeasureSize() below instead of repeating the two-axis clamp dance.
// The registered YGMeasureFunc signature itself is fixed by Yoga (positional),
// so this struct lives on the internal/delegation side only.
struct MeasureConstraint {
    float availW;
    YGMeasureMode wMode;
    float availH;
    YGMeasureMode hMode;
};

// Clamp a natural (width, height) to the offered space on both axes and return
// a YGSize. Content-measuring scroll/clip widgets use scrollMeasureSize() below
// instead (it defers a flex-filled axis to Yoga); other measure funcs (Label,
// Button, ...) end with this. One home means a future clamp change is a single
// edit instead of a sweep across every widget.
inline YGSize clampMeasureSize(float naturalW, float naturalH,
                               const MeasureConstraint& c)
{
    return {clampMeasure(naturalW, c.availW, c.wMode),
            clampMeasure(naturalH, c.availH, c.hMode)};
}

// A content-measuring scroll/clip widget (List/SelectionList/Table/Tree/
// TextEdit) that flex-fills its main axis must NOT let its content measure act
// as an unshrinkable floor there: Yoga measures a flex child against the
// parent's FULL inner extent, so clampMeasure would report the whole offered
// height as the basis and the widget would greedily claim it, crushing any
// non-fill sibling (header/body/footer clips the footer). Reporting 0 on a
// flex-filled axis makes Yoga's grow/shrink own that axis — the basis is 0, grow
// distributes the free space, and the widget yields room to siblings — exactly
// how a measure-less ScrollView behaves, WITHOUT dropping the measure func (so
// the cross axis still sizes naturally and there is no 0-size first frame).
// fillW/fillH come from TuiItem::scrollFillWidth/Height(), which the base sets
// from Tui.fillWidth/Height on the parent's *main* axis (cross-axis fill uses
// alignSelf Stretch and stays measured).
inline YGSize scrollMeasureSize(float natW, float natH, bool fillW, bool fillH,
                                const MeasureConstraint& c)
{
    return {fillW ? 0.0f : clampMeasure(natW, c.availW, c.wMode),
            fillH ? 0.0f : clampMeasure(natH, c.availH, c.hMode)};
}
}

class TuiScreenBase;

// Mouse event payload passed to TuiItem virtuals and pressed/released/
// positionChanged/wheel signals.  Mirrors QtQuick MouseEvent: handlers
// can call ev.accepted = false to bubble to the parent.
class TuiMouseEvent : public QObject {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(int button READ button CONSTANT)
    Q_PROPERTY(int x READ x CONSTANT)
    Q_PROPERTY(int y READ y CONSTANT)
    Q_PROPERTY(int modifiers READ modifiers CONSTANT)
    Q_PROPERTY(int wheelDelta READ wheelDelta CONSTANT)
    Q_PROPERTY(bool accepted READ accepted WRITE setAccepted)

public:
    explicit TuiMouseEvent(QObject* parent = nullptr) : QObject(parent) {}
    int  button() const     { return m_button; }
    int  x() const          { return m_x; }
    int  y() const          { return m_y; }
    int  modifiers() const  { return m_modifiers; }
    int  wheelDelta() const { return m_wheelDelta; }
    bool accepted() const   { return m_accepted; }
    void setAccepted(bool v){ m_accepted = v; }
    Q_INVOKABLE void accept() { m_accepted = true; }
    Q_INVOKABLE void ignore() { m_accepted = false; }

    int  m_button = 0;
    int  m_x = 0;
    int  m_y = 0;
    int  m_modifiers = 0;
    int  m_wheelDelta = 0;
    bool m_accepted = true;
};

class QQmlContext;
class TuiItem : public QObject, public QQmlParserStatus {
    Q_OBJECT
    QML_NAMED_ELEMENT(Item)
    Q_INTERFACES(QQmlParserStatus)

    Q_PROPERTY(int x READ x WRITE setX NOTIFY xChanged)
    Q_PROPERTY(int y READ y WRITE setY NOTIFY yChanged)
    Q_PROPERTY(int width READ width WRITE setWidth NOTIFY widthChanged)
    Q_PROPERTY(int height READ height WRITE setHeight NOTIFY heightChanged)
    Q_PROPERTY(bool visible READ isVisible WRITE setVisible NOTIFY visibleChanged)
    Q_PROPERTY(bool focus READ focus WRITE setFocus NOTIFY focusChanged)
    Q_PROPERTY(bool activeFocus READ hasActiveFocus NOTIFY activeFocusChanged)
    Q_PROPERTY(QQmlListProperty<QObject> data READ data CONSTANT)
    Q_PROPERTY(QQmlListProperty<TuiItem> children READ children CONSTANT)
    Q_PROPERTY(QQmlListProperty<QObject> resources READ resources CONSTANT)
    Q_PROPERTY(bool border READ border WRITE setBorder NOTIFY borderChanged)
    Q_PROPERTY(QString borderTitle READ borderTitle WRITE setBorderTitle NOTIFY borderTitleChanged)
    Q_PROPERTY(int borderFg READ borderFg WRITE setBorderFg NOTIFY borderFgChanged)
    Q_PROPERTY(int borderBg READ borderBg WRITE setBorderBg NOTIFY borderBgChanged)
    // Accepts "inherit" (default) / "on" / "off", or the bool aliases
    // true/false.  QVariant so QML can assign either a string or a bool.
    Q_PROPERTY(QVariant mouseEnabled READ mouseEnabled WRITE setMouseEnabled NOTIFY mouseEnabledChanged)
    // The palette this item (and its subtree) draws against.  Resolution walks
    // up the item tree, nearest themed ancestor wins (see roleStyle()).
    Q_PROPERTY(TuiTheme* theme READ theme WRITE setTheme NOTIFY themeChanged)
    // The widget-implementation skin this item (and its subtree) resolves
    // against.  Resolution walks up the item tree, nearest skinned ancestor
    // wins (see resolveSkin()).
    Q_PROPERTY(TuiSkin* skin READ skin WRITE setSkin NOTIFY skinChanged)
    // Intrinsic size for a leaf (no children).  -1 = unset (sized by flex).
    // When set, a Yoga measure func makes the item self-size to this content
    // (the basis for a QML-authored leaf widget like Label).
    Q_PROPERTY(int contentWidth READ contentWidth WRITE setContentWidth NOTIFY contentWidthChanged)
    Q_PROPERTY(int contentHeight READ contentHeight WRITE setContentHeight NOTIFY contentHeightChanged)
    // Flex container styling (the same knobs as the C++ Hbox/Vbox), so a plain
    // Item doubles as a layout container.  Values are the Tui.* layout enums
    // (e.g. flexDirection: Tui.Row, justifyContent: Tui.JustifyCenter).
    Q_PROPERTY(TuiAttached::FlexDirection flexDirection READ flexDirection WRITE setFlexDirection NOTIFY flexDirectionChanged)
    Q_PROPERTY(float spacing READ spacing WRITE setSpacing NOTIFY spacingChanged)
    Q_PROPERTY(float padding READ padding WRITE setPadding NOTIFY paddingChanged)
    Q_PROPERTY(TuiAttached::Justify justifyContent READ justifyContent WRITE setJustifyContent NOTIFY justifyContentChanged)
    Q_PROPERTY(TuiAttached::Align alignItems READ alignItems WRITE setAlignItems NOTIFY alignItemsChanged)
    Q_PROPERTY(TuiAttached::FlexWrap flexWrap READ flexWrap WRITE setFlexWrap NOTIFY flexWrapChanged)
    // Declarative hardware-cursor position/shape (absolute screen cells) for
    // QML-authored text widgets.  When any is explicitly set, cursorInfo()
    // returns these values instead of the default false.  Named *Screen* to
    // distinguish from a widget's text caret (e.g. TextEdit's cursorRow/Col,
    // which are line/column in characters, not cells).  C++ subclasses that
    // override cursorInfo() are unaffected.
    Q_PROPERTY(int cursorScreenCol READ cursorScreenCol WRITE setCursorScreenCol NOTIFY cursorScreenColChanged)
    Q_PROPERTY(int cursorScreenRow READ cursorScreenRow WRITE setCursorScreenRow NOTIFY cursorScreenRowChanged)
    Q_PROPERTY(int cursorShape READ cursorShape WRITE setCursorShape NOTIFY cursorShapeChanged)
    // Settable equivalent of the acceptsTab() virtual: a QML widget sets this
    // true so the screen delivers Tab to it instead of moving focus.
    Q_PROPERTY(bool acceptsTab READ acceptsTab WRITE setAcceptsTab NOTIFY acceptsTabChanged)
    Q_CLASSINFO("DefaultProperty", "data")

public:
    // Per-item mouse participation policy.  Tri-state so that "inherit"
    // (the default) defers to the nearest explicit ancestor, and ultimately
    // to Screen.mouseMode.  See effectiveMouseEnabled().
    enum MousePolicy { MouseInherit, MouseOn, MouseOff };

    explicit TuiItem(QObject* parent = nullptr);
    ~TuiItem() override;

    int  x() const;
    void setX(int v);
    int  y() const;
    void setY(int v);
    int  width() const;
    void setWidth(int v);
    int  height() const;
    void setHeight(int v);
    bool isVisible() const;
    void setVisible(bool v);
    bool focus() const;
    void setFocus(bool v);
    bool hasActiveFocus() const;
    // Take the keyboard, as in QtQuick. `focus: true` only says that the item may
    // have it: setting that again does nothing.
    Q_INVOKABLE void forceActiveFocus();

    QQmlListProperty<QObject> data();
    QQmlListProperty<TuiItem> children();
    QQmlListProperty<QObject> resources();

    bool  border() const;
    void  setBorder(bool v);
    QString borderTitle() const;
    void  setBorderTitle(const QString& v);
    int   borderFg() const;
    void  setBorderFg(int v);
    int   borderBg() const;
    void  setBorderBg(int v);

    QVariant mouseEnabled() const;
    void     setMouseEnabled(const QVariant& v);

    TuiTheme* theme() const { return m_theme; }
    void      setTheme(TuiTheme* t);

    TuiSkin* skin() const { return m_skin; }
    void     setSkin(TuiSkin* s);

    // Resolve a widget name to its implementing Component by walking
    // self -> ancestors for the nearest item with a `skin`, then delegating to
    // that skin's resolve() (which walks its own `base` chain).  Returns
    // nullptr when no skin is in scope -- the signal to use the document's own
    // type, so no-skin apps are untouched.  The shared lookup both later
    // resolvers (per-document, per-subtree) call.
    Q_INVOKABLE QQmlComponent* resolveSkin(const QString& name) const;

    int  contentWidth() const;
    void setContentWidth(int v);
    int  contentHeight() const;
    void setContentHeight(int v);
    TuiAttached::FlexDirection flexDirection() const;
    void    setFlexDirection(TuiAttached::FlexDirection v);
    float spacing() const;
    void  setSpacing(float v);
    float padding() const;
    void  setPadding(float v);
    TuiAttached::Justify justifyContent() const;
    void  setJustifyContent(TuiAttached::Justify v);
    TuiAttached::Align alignItems() const;
    void  setAlignItems(TuiAttached::Align v);
    TuiAttached::FlexWrap flexWrap() const;
    void  setFlexWrap(TuiAttached::FlexWrap v);

    // Resolve a theme role to a concrete Style by walking self -> ancestors:
    // each themed ancestor fills still-unset fg/bg fields and OR-merges attrs;
    // a theme with inherit() == false stops the walk (isolated).  Returns
    // {-1,-1,0} (terminal default) when no theme is in scope.
    tui::Style roleStyle(tui::Role role) const;

    // The Base role with explicit per-widget overrides applied on top
    // (fg/bg >= 0 win; attrs OR-merged).  The common case for content widgets.
    tui::Style themed(tui::Role role, int fg = -1, int bg = -1,
                      int attrs = 0) const;

    // Overlay the Focus role onto `s` for a focused widget; when no Focus role
    // is defined anywhere, falls back to the historical AttrReverse highlight.
    tui::Style focusStyle(tui::Style s) const;

    // Resolve a secondary role (Accent or Muted) with fallback to an
    // already-resolved base style.  Per field: if the role sets it, use it;
    // otherwise inherit from base.  Attrs are OR-merged from both.
    tui::Style secondaryStyle(tui::Role role, tui::Style base) const;

    // Resolve the Muted role with a consistent attr fallback: role attrs win,
    // else base.attrs are preserved, else AttrDim.  This is the single place
    // that decides what "muted but no explicit attrs" means.
    tui::Style mutedStyle(tui::Style base) const;

    // Glyph-role resolution (the chrome-character cascade; sibling of
    // roleStyle).  glyphPreset() walks self->ancestors for the nearest theme
    // that sets this role's preset name (stopping at inherit:false); ""
    // (= the built-in default preset) when none does.  unicodeGlyphs()
    // resolves the shared tri-state UTF-8 flag (first theme that sets it wins;
    // else auto-detect from the locale).  The resolved* helpers turn those
    // into concrete chars via tui-glyphs.h.
    QString glyphPreset(tui::Glyph g) const;
    Q_INVOKABLE bool unicodeGlyphs() const;
    tui::BorderGlyphs resolvedBorderGlyphs() const;

    // --- QML-facing theme resolver bridge ---
    // Wrap the C++ resolvers for QML access: role names as strings,
    // return {fg, bg, attrs} QVariantMaps.  Pure query wrappers over the
    // existing tree-walk resolvers — no new state or logic.
    Q_INVOKABLE QVariantMap resolveRole(const QString& roleName) const;
    Q_INVOKABLE QVariantMap resolveThemed(const QString& roleName, int fg, int bg, int attrs) const;
    Q_INVOKABLE QVariantMap resolveFocus(const QVariantMap& baseStyle) const;
    Q_INVOKABLE QVariantMap resolveSecondary(const QString& roleName, const QVariantMap& baseStyle) const;
    Q_INVOKABLE QVariantMap resolveMuted(const QVariantMap& baseStyle) const;

    // Resolved glyph helpers — one call per concrete character, combining
    // glyphPreset() + unicodeGlyphs() + the tui::*() function.
    Q_INVOKABLE QString resolvedButtonOpen() const;
    Q_INVOKABLE QString resolvedButtonClose() const;
    Q_INVOKABLE QString resolvedToggleOn() const;
    Q_INVOKABLE QString resolvedToggleOff() const;
    Q_INVOKABLE QString resolvedMarker() const;
    Q_INVOKABLE int     resolvedScrollbarThumb() const;

    // Resolved participation: walk self->ancestors, first explicit On/Off
    // wins; if none is explicit, fall back to Screen.mouseMode (Implicit ->
    // true, Explicit/None -> false).  Used by the mouse dispatcher.
    bool    effectiveMouseEnabled() const;

    int     childCount() const;           // all children (including internal)
    int     authorChildCount() const;      // children visible to QML authors
    TuiItem* childAt(int i) const;         // all children (including internal)
    TuiItem* authorChildAt(int i) const;   // children visible to QML authors
    // Put `child` at `index`, taking it out of the item it was in before.
    virtual void insertChild(int index, TuiItem* child);

    bool    isInternal() const { return m_internal; }
    void    setInternal(bool v) { m_internal = v; }

    YGNodeRef yogaNode() const { return m_ygNode; }

    // The Yoga node that child items' nodes are parented under.  Defaults to
    // m_ygNode.  A scroll container overrides this to a private content root,
    // so its (overflowing) content does NOT inflate the viewport node's size
    // in the main layout pass — the viewport is sized by its flex parent and
    // the content is laid out separately.  See TuiScrollView.
    virtual YGNodeRef yogaContentNode() const { return m_ygNode; }

    void classBegin() override;
    void componentComplete() override;

    void scheduleLayout();

    // Draw this item.  A widget with a look of its own (skinRoleName()) draws that,
    // see drawLook().  Any other item gets its whole rect in a painter and emits
    // paintRequested(p), so a plain Item (or a QML subclass) draws via
    // onPaintRequested.
    virtual void paint(tui::CellBuffer& buf, tui::ColorTier tier);
    virtual bool clipsChildren() const;
    virtual bool acceptsTab() const;
    void setAcceptsTab(bool v);

    // True for items that float above the normal tree (Popup): they are
    // skipped by the in-tree paint/iteration and instead painted last by the
    // screen's overlay pass, and they scope focus/mouse dispatch while open.
    virtual bool isOverlay() const;

    // Shift this item and its whole subtree by (dx, dy) in absolute screen
    // coordinates.  Called after applyLayoutResults() to reposition an
    // overlay (e.g. center a Popup) without re-running Yoga.
    void translateSubtree(int dx, int dy);

    // For a clipsChildren container, the scroll offset applied to its content
    // space when mapping child (content-local) coordinates into the viewport.
    // Non-scrolling virtual surfaces (Canvas) return 0.  Used by directional
    // focus navigation to map a clipped descendant's rect into screen space
    // and discard targets scrolled out of view.  Default: 0.
    virtual int contentScrollX() const;
    virtual int contentScrollY() const;

    // Inset of this item's child/content coordinate space within its own rect
    // (e.g. a border or padding steals the outer ring, so content origin (0,0)
    // sits at the item's top-left + this inset).  Used alongside
    // contentScrollX/Y to map clipped descendants into screen space.  Default 0.
    virtual int contentOriginX() const { return 0; }
    virtual int contentOriginY() const { return 0; }
    virtual int  contentBarColumns() const { return 0; }    // at its right edge

    // Reports the 0-based buffer cell and DECSCUSR shape of this item's text
    // cursor (same coords the item writes in paint()).  Returns false if the
    // item has no cursor or the cursor is outside its visible viewport.
    // The Screen uses this to drive the real terminal cursor.  Default: false.
    virtual bool cursorInfo(int& col, int& row, int& shapeCode) const;

    // QML-facing cursor properties — when any is explicitly set, the base
    // cursorInfo() returns those values (see above).  Shape codes match
    // DECSCUSR: 1 = blinking block, 5 = blinking bar, etc.
    int  cursorScreenCol() const;
    void setCursorScreenCol(int v);
    int  cursorScreenRow() const;
    void setCursorScreenRow(int v);
    int  cursorShape() const;
    void setCursorShape(int v);

    // True when the real terminal hardware cursor should drive this item: it
    // is reachable from a Screen with hardwareCursor() enabled and has no
    // virtual-surface (clipsChildren) ancestor whose buffer-local coordinates
    // would make x()/y() non-screen cells.  Used both by the Screen and by
    // text widgets (to suppress the synthetic painted cursor cell).
    Q_INVOKABLE bool hardwareCursorActive() const;

    // Mark the in-flight key as consumed from a QML keyPressed handler, so it
    // stops bubbling to ancestor containers / directional focus nav — the
    // declarative equivalent of a C++ widget's keyEvent() returning true.
    // No-op outside a keyPressed emission.
    Q_INVOKABLE void acceptKey();

    // QML-facing forwarders for the protected schedulers below: a pure-QML
    // widget whose visual changes are NOT driven by an input event (a Spinner
    // on a Timer, a Progress whose value updates from async work) calls
    // requestRender() to repaint; requestLayout() additionally re-runs Yoga
    // (use when a change affects the widget's measured size). Same role as
    // acceptKey() — surfacing an existing internal call to QML, not new logic.
    // Adopt a dynamically created item as a visual child. QML's
    // createObject(parent) only sets the QObject parent — it is the declarative
    // `data` default property that routes an item into the child list, and
    // dynamic creation bypasses it, so the item would never lay out or paint.
    // Teardown needs no counterpart: ~TuiItem unlinks itself.
    Q_INVOKABLE void adopt(TuiItem* child);

    Q_INVOKABLE void requestRender() { scheduleRender(); }
    Q_INVOKABLE void requestLayout() { scheduleLayout(); }

    // True on an axis the base has marked as flex-filled — the parent's MAIN
    // axis with Tui.fillWidth/Height set (set in applyAttachedProps).  A scroll
    // widget's measure func reads these to report 0 on a filled axis (see
    // tui::scrollMeasureSize) so Yoga's grow/shrink owns it and the widget can
    // share the bounded axis with siblings instead of claiming it all.
    bool scrollFillWidth() const  { return m_scrollFillWidth; }
    bool scrollFillHeight() const { return m_scrollFillHeight; }

    // Mouse event handlers — default impls emit the corresponding signal
    // (pressed/released/positionChanged/wheel) with the event object.
    // Override in widgets to consume.  ev->accepted defaults to true on
    // entry; set to false to bubble to the parent's handler.
    virtual void mousePressEvent(TuiMouseEvent* event);
    virtual void mouseReleaseEvent(TuiMouseEvent* event);
    virtual void mouseMoveEvent(TuiMouseEvent* event);
    virtual void wheelEvent(TuiMouseEvent* event);

    // --- The look of a widget -------------------------------------------------
    // A skinnable widget keeps its state/behavior/bindings (it is never
    // replaced). It has a name, the key in a Skin, and draws its look in the
    // cells inside its border and padding.  With a skin, or with children, an
    // internal child does that instead (the "appearance") and the children flow
    // beside it: the one the skin makes, or one that calls these functions.
    virtual QString skinRoleName() const { return QString(); }
    virtual void    drawLook(TuiPainter* p) { Q_UNUSED(p) }
    virtual YGSize  measureLook(const tui::MeasureConstraint& c) { Q_UNUSED(c) return {0, 0}; }
    // Whether it takes all the room its children leave.
    virtual bool    lookFills() const { return false; }

    // The cells inside border and padding, in the terms of x() and y().
    QRect contentRect() const;
    // Those the look is in: what the mouse, the cursor and scrolling work with.
    QRect lookRect() const;

    TuiItem* m_appearance = nullptr;  // internal child that draws the look
    TuiItem* m_cppApp     = nullptr;  // set iff m_appearance is the C++ default

    // Propagate computed Yoga layout into m_x/m_y/m_width/m_height. A hidden item
    // keeps what it had. The change signals come later, from the Screen
    // (takeGeometryChanges), when the whole tree has its new place.
    virtual void applyLayoutResults();

    // Read TuiAttached properties and push them to the Yoga node.
    virtual void applyAttachedProps();

signals:
    void xChanged();
    void yChanged();
    void widthChanged();
    void heightChanged();
    void visibleChanged();
    void focusChanged();
    void activeFocusChanged();
    void keyPressed(int key, const QString& text);
    void borderChanged();
    void borderTitleChanged();
    void borderFgChanged();
    void borderBgChanged();
    void mouseEnabledChanged();
    void themeChanged();
    void skinChanged();
    void contentWidthChanged();
    void contentHeightChanged();
    void flexDirectionChanged();
    void spacingChanged();
    void paddingChanged();
    void justifyContentChanged();
    void alignItemsChanged();
    void flexWrapChanged();
    void cursorScreenColChanged();
    void cursorScreenRowChanged();
    void cursorShapeChanged();
    void acceptsTabChanged();
    void pressed(TuiMouseEvent* event);
    void released(TuiMouseEvent* event);
    void positionChanged(TuiMouseEvent* event);
    void wheel(TuiMouseEvent* event);
    // Emitted by the base paint() so QML (or any item) can draw its content.
    // `p` is valid only for the duration of the handler.
    void paintRequested(TuiPainter* p);

protected:
    void        scheduleRender();
    TuiScreenBase*  findScreen() const;    // itself, if it is one

    // Retarget the shared painter to this item's current rect and return it,
    // for use inside a paint() override.  Coordinates passed to the painter are
    // item-local; it offsets to x()/y() and clips to width()/height().
    TuiPainter* beginPaint(tui::CellBuffer& buf);
    // The same for a part of it.
    TuiPainter* beginPaint(tui::CellBuffer& buf, const QRect& area);

    // For the constructor of a widget that is as large as its look.
    void useLookMeasure();
    // The look may have another size now.
    void lookChanged();
    // Whether a press is for the widget itself. One of another button is emitted as
    // pressed(), for a menu, and goes on to the parent if nobody listens.
    bool isLeftPress(TuiMouseEvent* event);

    // Called by the focus dispatch chain.  Base implementation emits
    // keyPressed(key, text) and returns false (unhandled).  Subclasses
    // override to handle keys internally and return true when they consume
    // the key; an unhandled (false) arrow key bubbles to the Screen, which
    // may use it for directional focus navigation.
    virtual bool keyEvent(const tui::KeyEvent& e);
    void childEvent(QChildEvent* event) override;

    // `child` came into m_children (also during construction) or is out of it. It
    // may be in its destructor then.
    virtual void childInserted(TuiItem* child) { Q_UNUSED(child) }
    virtual void childRemoved(TuiItem* child) { Q_UNUSED(child) }

    // For the constructor of a container: the values its layout properties start with.
    void presetFlex(TuiAttached::FlexDirection direction,
                    TuiAttached::FlexWrap wrap = TuiAttached::NoWrap,
                    TuiAttached::Align alignItems = TuiAttached::AlignStretch);
    // A viewport fills its parent when nothing says how large it is to be.
    virtual bool fillsByDefault() const { return false; }
    bool isComplete() const { return m_complete; }
    // Take the layout's rectangle into m_x/m_y/m_width/m_height.
    void takeLayoutRect();

    // The change signals that are due after a layout, as bits: 1, 2, 4 and 8 for x, y,
    // width and height, from 16 on for what else follows from the layout.
    virtual int  takeGeometryChanges();
    virtual void emitGeometryChanges(int changes);
    // For a viewport: scroll as little as shows `area` of the content.
    virtual void reveal(const QRect& area) { Q_UNUSED(area) }

    QVector<TuiItem*> m_children;
    TuiItem*  m_parentItem = nullptr;   // whose m_children holds this item
    YGNodeRef m_ygNode = nullptr;
    int  m_x = 0;
    int  m_y = 0;
    int  m_width = 0;
    int  m_height = 0;

    friend class TuiScreenBase;
    friend class TuiRepeater;

private:
    // Model-B helpers (called from componentComplete()).
    void     engageContainerLayout();           // drop measure func + become Row
    // Yoga aborts the process over a child in a node with a measure function:
    // before one comes in, a self-measuring widget becomes a container.
    void     prepareForChild();
    QQmlComponent* skinComponent() const;       // the skin's entry for this widget
    TuiItem* beginSkinAppearance(QQmlComponent* comp);
    void     setupAppearance();                 // create + engage the delegate
    void     setupLateAppearances();            // this subtree came into a skinned one

    static void    appendData(QQmlListProperty<QObject>* list, QObject* obj);
    static void    appendChild(QQmlListProperty<TuiItem>* list, TuiItem* item);
    static void    appendItem(TuiItem* self, TuiItem* item);
    static qsizetype childCountCb(QQmlListProperty<TuiItem>* list);
    static TuiItem* childAtCb(QQmlListProperty<TuiItem>* list, qsizetype index);
    static qsizetype resourceCountCb(QQmlListProperty<QObject>* list);
    static QObject* resourceAtCb(QQmlListProperty<QObject>* list, qsizetype index);

    void syncYogaChildren();
    // Take `child` out of m_children and out of the layout. Does not delete it.
    void unlinkChild(TuiItem* child);
    void setActiveFocusInternal(bool v);

    // Push the flex container style onto the Yoga node.  Only invoked once a
    // flex property has been set (m_flexConfigured), so a plain Item / a C++
    // widget that never touches these is left exactly as it was.
    void applyFlexStyle();
    // Install or drop the content-size measure func.  A Yoga node may have a
    // measure func XOR children, so it is installed only for a sized leaf and
    // dropped once children appear.  Guarded by m_usesContentMeasure so it
    // never disturbs a widget that installs its own measure func.  Virtual so
    // a viewport (sized by its parent, never by its content) can suppress it.
    virtual void updateMeasureFunc();

    bool m_visible = true;
    bool m_focus = false;
    bool m_activeFocus = false;
    bool m_complete = false;
    bool m_explicitWidth = false;
    bool m_explicitHeight = false;
    // The width/height the script assigned, kept separate from m_width/m_height
    // (which hold the latest layout result and can be zeroed by a display:none
    // render). Used as the authoritative source when (re-)applying the Yoga
    // style, so an item that toggles visibility keeps its requested size.
    int  m_explicitWidthValue = 0;
    int  m_explicitHeightValue = 0;
    // The same for x/y: written relative to the parent, m_x/m_y are on the screen.
    bool m_explicitX = false;
    bool m_explicitY = false;
    int  m_explicitXValue = 0;
    int  m_explicitYValue = 0;
    // What the last change signals were about.
    int  m_seenX = 0, m_seenY = 0, m_seenWidth = 0, m_seenHeight = 0;
    // The layout style the constructor of a widget gave its node: what holds where
    // neither an explicit size nor a Tui.* property says something else.
    struct OwnStyle {
        float   grow = 0, shrink = 0;
        YGValue width = YGValueAuto, height = YGValueAuto;
        YGValue minWidth = YGValueUndefined, minHeight = YGValueUndefined;
    };
    std::optional<OwnStyle> m_ownStyle;
    QVector<QObject*> m_resources;
    bool     m_border = false;
    QString  m_borderTitle;
    int      m_borderFg = -1;
    int      m_borderBg = -1;
    MousePolicy m_mousePolicy = MouseInherit;
    QPointer<TuiTheme> m_theme;
    QPointer<TuiSkin>  m_skin;
    // The script's value of both: one it made itself, with createObject(null),
    // would be collected, however much it is in use here.
    QJSValue  m_themeHold;
    QJSValue  m_skinHold;
    bool m_keyAccepted = false;  // set by acceptKey() during keyPressed emit
    TuiPainter m_painter;        // shared per-paint draw surface (retargeted)

    // Self-sizing leaf + flex-container styling (folded in from the former
    // Paintable).  All inert until used: m_usesContentMeasure / m_flexConfigured
    // gate the Yoga touch points so unstyled items behave exactly as before.
    int m_contentWidth = -1;
    int m_contentHeight = -1;
    bool m_usesContentMeasure = false;
    TuiAttached::FlexDirection m_flexDirection = TuiAttached::Column;  // Yoga default
    bool  m_flexDirectionSet = false;     // by the document
    float m_spacing = 0;
    float m_padding = 0;
    TuiAttached::Justify m_justifyContent = TuiAttached::JustifyFlexStart;
    TuiAttached::Align   m_alignItems = TuiAttached::AlignStretch;
    TuiAttached::FlexWrap    m_flexWrap = TuiAttached::NoWrap;
    bool  m_flexConfigured = false;
    // Declarative cursor info (set from QML, read by base cursorInfo()).
    int  m_cursorScreenCol = -1;
    int  m_cursorScreenRow = -1;
    int  m_cursorShape = 0;
    bool m_cursorInfoExplicit = false;
    bool m_acceptsTab = false;
    bool m_internal = false;  // hidden from the QML-facing children list
    bool m_settingUpAppearance = false;
    QPointer<QQmlComponent> m_skinComponent;  // which made this item, as an appearance
    // Axis flex-filled by an attached Tui.fill* (parent's main axis).  Read by a
    // scroll widget's measure func via scrollFillWidth/Height(); see scrollMeasureSize.
    bool m_scrollFillWidth = false;
    bool m_scrollFillHeight = false;
};
