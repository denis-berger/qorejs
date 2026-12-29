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

// A measure function must not report more than the layout offers, or a list would be as long as its
// content instead of scrolling within its place. Without a bound (Undefined) the natural size stands.
// It only makes smaller: for what fills an axis there is scrollMeasureSize().
inline float clampMeasure(float natural, float avail, YGMeasureMode mode)
{
    if (mode != YGMeasureModeUndefined && avail >= 0 && natural > avail)
        return avail;
    return natural;
}

// What the layout offers, as Yoga tells it to a measure function.
struct MeasureConstraint {
    float availW;
    YGMeasureMode wMode;
    float availH;
    YGMeasureMode hMode;
};

// The result of a measure function: the natural size, within what is offered. What scrolls uses
// scrollMeasureSize().
inline YGSize clampMeasureSize(float naturalW, float naturalH,
                               const MeasureConstraint& c)
{
    return {clampMeasure(naturalW, c.availW, c.wMode),
            clampMeasure(naturalH, c.availH, c.hMode)};
}

// The same for what scrolls (List, SelectionList, Table, Tree, TextEdit): 0 on an axis that it fills.
// Yoga measures a child against ALL the room of its parent, so clampMeasureSize() would let a long
// list claim the whole of it and crush its siblings. With 0 it starts from nothing and gets what is
// left. To have no measure function is no way out: the other axis has to be measured, and the first
// frame would have size 0. For fillW and fillH see TuiItem::scrollFillWidth().
inline YGSize scrollMeasureSize(float natW, float natH, bool fillW, bool fillH,
                                const MeasureConstraint& c)
{
    return {fillW ? 0.0f : clampMeasure(natW, c.availW, c.wMode),
            fillH ? 0.0f : clampMeasure(natH, c.availH, c.hMode)};
}
}

class TuiScreenBase;

// The event of the mouse signals and handlers, like that of QtQuick: `accepted = false` passes it on
// to the parent.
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
    // "inherit" (default), "on" or "off", or a bool, so it is a QVariant. See effectiveMouseEnabled().
    Q_PROPERTY(QVariant mouseEnabled READ mouseEnabled WRITE setMouseEnabled NOTIFY mouseEnabledChanged)
    // The colors for this item and what is in it: see roleStyle().
    Q_PROPERTY(TuiTheme* theme READ theme WRITE setTheme NOTIFY themeChanged)
    // What draws the widgets in it: see resolveSkin().
    Q_PROPERTY(TuiSkin* skin READ skin WRITE setSkin NOTIFY skinChanged)
    // The size of an item without children, -1: it is up to the layout. By this a widget written in QML
    // is as large as its content.
    Q_PROPERTY(int contentWidth READ contentWidth WRITE setContentWidth NOTIFY contentWidthChanged)
    Q_PROPERTY(int contentHeight READ contentHeight WRITE setContentHeight NOTIFY contentHeightChanged)
    // How the children are laid out, as in Hbox and Vbox: any item can be a container. The values are
    // enums of Tui (Tui.Row, Tui.JustifyCenter).
    Q_PROPERTY(TuiAttached::FlexDirection flexDirection READ flexDirection WRITE setFlexDirection NOTIFY flexDirectionChanged)
    Q_PROPERTY(float spacing READ spacing WRITE setSpacing NOTIFY spacingChanged)
    Q_PROPERTY(float padding READ padding WRITE setPadding NOTIFY paddingChanged)
    Q_PROPERTY(TuiAttached::Justify justifyContent READ justifyContent WRITE setJustifyContent NOTIFY justifyContentChanged)
    Q_PROPERTY(TuiAttached::Align alignItems READ alignItems WRITE setAlignItems NOTIFY alignItemsChanged)
    Q_PROPERTY(TuiAttached::FlexWrap flexWrap READ flexWrap WRITE setFlexWrap NOTIFY flexWrapChanged)
    // The terminal's cursor for a text widget written in QML, in cells of the screen: what cursorInfo()
    // returns once one of them is set. (The cursorRow and cursorCol of a TextEdit are lines and
    // characters.)
    Q_PROPERTY(int cursorScreenCol READ cursorScreenCol WRITE setCursorScreenCol NOTIFY cursorScreenColChanged)
    Q_PROPERTY(int cursorScreenRow READ cursorScreenRow WRITE setCursorScreenRow NOTIFY cursorScreenRowChanged)
    Q_PROPERTY(int cursorShape READ cursorShape WRITE setCursorShape NOTIFY cursorShapeChanged)
    // Tab goes to the item and does not move the focus.
    Q_PROPERTY(bool acceptsTab READ acceptsTab WRITE setAcceptsTab NOTIFY acceptsTabChanged)
    Q_CLASSINFO("DefaultProperty", "data")

public:
    // See effectiveMouseEnabled().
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

    // What makes the look of the widget `name`: asked is the nearest `skin` up the tree. Null if there
    // is none, and the widget keeps its own look.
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

    // The style of a role. Each theme up the tree fills in the colors that are still unset and adds its
    // attributes, up to one with `inherit: false`. {-1,-1,0}, the terminal's own, if none has it.
    tui::Style roleStyle(tui::Role role) const;

    // The same with what the widget itself sets on top (fg and bg if >= 0, attributes are added).
    tui::Style themed(tui::Role role, int fg = -1, int bg = -1,
                      int attrs = 0) const;

    // `s` with the Focus role on top. If no theme has that role: reversed.
    tui::Style focusStyle(tui::Style s) const;

    // A role such as Accent or Muted. What it leaves unset comes from `base`, attributes are added.
    tui::Style secondaryStyle(tui::Role role, tui::Style base) const;

    // The Muted role. If it has no attributes: those of `base`, else AttrDim.
    tui::Style mutedStyle(tui::Style base) const;

    // The same for the characters widgets are drawn with (tui-glyphs.h). glyphPreset() is the name
    // in the nearest theme that has one for this role, "" for the built-in one. unicodeGlyphs() is
    // what the first theme says that says anything, else it goes by the locale.
    QString glyphPreset(tui::Glyph g) const;
    Q_INVOKABLE bool unicodeGlyphs() const;
    tui::BorderGlyphs resolvedBorderGlyphs() const;

    // --- the same for QML ---
    // Roles by their names, styles as maps { fg, bg, attrs }.
    Q_INVOKABLE QVariantMap resolveRole(const QString& roleName) const;
    Q_INVOKABLE QVariantMap resolveThemed(const QString& roleName, int fg, int bg, int attrs) const;
    Q_INVOKABLE QVariantMap resolveFocus(const QVariantMap& baseStyle) const;
    Q_INVOKABLE QVariantMap resolveSecondary(const QString& roleName, const QVariantMap& baseStyle) const;
    Q_INVOKABLE QVariantMap resolveMuted(const QVariantMap& baseStyle) const;

    // One character each.
    Q_INVOKABLE QString resolvedButtonOpen() const;
    Q_INVOKABLE QString resolvedButtonClose() const;
    Q_INVOKABLE QString resolvedToggleOn() const;
    Q_INVOKABLE QString resolvedToggleOff() const;
    Q_INVOKABLE QString resolvedMarker() const;
    Q_INVOKABLE int     resolvedScrollbarThumb() const;

    // Whether the item takes part in mouse events. "off" holds for all that is in an item. "on" is
    // for the item alone: a Label in it stays transparent, and the click is for the item.
    // "inherit": only if Screen.mouseMode is Implicit.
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

    // Where the nodes of the children are. A viewport has a node of its own for them: what is in it is
    // laid out apart and does not count for the size of the viewport.
    virtual YGNodeRef yogaContentNode() const { return m_ygNode; }

    void classBegin() override;
    void componentComplete() override;

    void scheduleLayout();

    // Draws the item: the look of a widget that has one (skinRoleName()), else paintRequested(p) with a
    // painter for the whole item.
    virtual void paint(tui::CellBuffer& buf, tui::ColorTier tier);
    virtual bool clipsChildren() const;
    virtual bool acceptsTab() const;
    void setAcceptsTab(bool v);

    // For what floats above the others (Popup). The screen paints it last, and it can keep focus and
    // mouse to itself while it is open.
    virtual bool isOverlay() const;

    // Moves the item with all that is in it, after the layout: to center a Popup, for example.
    void translateSubtree(int dx, int dy);

    // How far the content of a viewport is scrolled. With contentOriginX() the screen finds out where
    // something in it is, and whether it is in view (directional focus).
    virtual int contentScrollX() const;
    virtual int contentScrollY() const;

    // Where the content begins in the item, within border and padding.
    virtual int contentOriginX() const { return 0; }
    virtual int contentOriginY() const { return 0; }
    virtual int  contentBarColumns() const { return 0; }    // at its right edge

    // The cursor of the item, in the cells it paints in, and its shape (DECSCUSR). False if it has
    // none or it is out of view.
    virtual bool cursorInfo(int& col, int& row, int& shapeCode) const;

    int  cursorScreenCol() const;
    void setCursorScreenCol(int v);
    int  cursorScreenRow() const;
    void setCursorScreenRow(int v);
    // The shape as in DECSCUSR: 1 is a blinking block, 5 a blinking bar.
    int  cursorShape() const;
    void setCursorShape(int v);

    // Whether the terminal's own cursor can stand in this item: the screen uses it, and the item is not
    // in a viewport, where positions are others. If not, a text widget paints one.
    Q_INVOKABLE bool hardwareCursorActive() const;

    // For onKeyPressed: the key is used and does not go on to the parent. In C++ keyEvent() returns
    // true.
    Q_INVOKABLE void acceptKey();

    // Makes an item that was created at runtime a child. createObject(parent) only sets the QObject
    // parent, so the item would neither be laid out nor painted. An item that is destroyed takes itself
    // out.
    Q_INVOKABLE void adopt(TuiItem* child);

    // For a widget written in QML that changes without an event, by a Timer for example.
    // requestLayout() if its size may change as well.
    Q_INVOKABLE void requestRender() { scheduleRender(); }
    Q_INVOKABLE void requestLayout() { scheduleLayout(); }

    // On an axis that it fills, the main one of its parent: see tui::scrollMeasureSize().
    bool scrollFillWidth() const  { return m_scrollFillWidth; }
    bool scrollFillHeight() const { return m_scrollFillHeight; }

    // These emit pressed, released, positionChanged and wheel. For a widget to override: `accepted` is
    // true at first, false passes the event on to the parent.
    virtual void mousePressEvent(TuiMouseEvent* event);
    virtual void mouseReleaseEvent(TuiMouseEvent* event);
    virtual void mouseMoveEvent(TuiMouseEvent* event);
    virtual void wheelEvent(TuiMouseEvent* event);

    // --- The look of a widget -------------------------------------------------
    // A widget with a look has a name, its key in a Skin, and draws in the cells inside its border and
    // padding. With a skin, or with children, an item inside it does that instead (the "appearance"),
    // and the children are beside it: one that the skin makes, or one that calls these functions.
    // State, behavior and bindings stay with the widget.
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
    // For onPaintRequested. `p` is valid in the handler only.
    void paintRequested(TuiPainter* p);

protected:
    void        scheduleRender();
    TuiScreenBase*  findScreen() const;    // itself, if it is one

    // The painter for paint(): its coordinates count from the item, and nothing is drawn outside.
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

    // Returns whether the key was used. If not, it goes on to the parent, and in the end an arrow key
    // moves the focus. This one emits keyPressed, see acceptKey().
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
    // For the appearance: see skinRoleName().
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

    // Only once one of these properties was set (m_flexConfigured): other items stay as they are.
    void applyFlexStyle();
    // A node has a measure function or children, never both: so only an item with a content size and
    // without children gets one. A widget with a measure function of its own is left alone
    // (m_usesContentMeasure). A viewport has none, its parent gives it its size.
    virtual void updateMeasureFunc();

    bool m_visible = true;
    bool m_focus = false;
    bool m_activeFocus = false;
    bool m_complete = false;
    bool m_explicitWidth = false;
    bool m_explicitHeight = false;
    // The size the script gave. The layout is worked out from it, m_width and m_height are the result.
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

    // The content size and the layout of the children.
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
    int  m_cursorScreenCol = -1;
    int  m_cursorScreenRow = -1;
    int  m_cursorShape = 0;
    bool m_cursorInfoExplicit = false;
    bool m_acceptsTab = false;
    bool m_internal = false;  // hidden from the QML-facing children list
    bool m_settingUpAppearance = false;
    QPointer<QQmlComponent> m_skinComponent;  // which made this item, as an appearance
    // See scrollFillWidth().
    bool m_scrollFillWidth = false;
    bool m_scrollFillHeight = false;
};
