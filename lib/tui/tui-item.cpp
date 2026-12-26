#include "tui-item.h"

#include "js-hold.h"
#include "tui-attached.h"
#include "tui-glyphs.h"
#include "tui-screen-base.h"
#include "tui-theme.h"
#include "tui/input/key.h"
#include "tui/render/ansi-emitter.h"
#include "tui/render/cell-buffer.h"

#include <QJSValue>
#include <QMetaMethod>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QScopedValueRollback>

// -----------------------------------------------------------------------------

// Measure func for a content-sized leaf: report the item's contentWidth/Height
// (0 for an unset axis) so a QML-authored leaf widget self-sizes to its text.
static YGSize itemContentMeasure(YGNodeConstRef node, float, YGMeasureMode,
                                 float, YGMeasureMode)
{
    auto* it = static_cast<TuiItem*>(YGNodeGetContext(node));
    if (!it)
        return {0, 0};
    float w = (it->contentWidth()  >= 0) ? float(it->contentWidth())  : 0.0f;
    float h = (it->contentHeight() >= 0) ? float(it->contentHeight()) : 0.0f;
    return {w, h};
}

// -----------------------------------------------------------------------------
// QML resolver bridge helpers

static tui::Role roleFromName(const QString& name)
{
    if (name == QLatin1String("accent"))
        return tui::Role::Accent;
    if (name == QLatin1String("focus"))
        return tui::Role::Focus;
    if (name == QLatin1String("selection"))
        return tui::Role::Selection;
    if (name == QLatin1String("header"))
        return tui::Role::Header;
    if (name == QLatin1String("muted"))
        return tui::Role::Muted;
    if (name == QLatin1String("border"))
        return tui::Role::Border;
    return tui::Role::Base;
}

// -----------------------------------------------------------------------------

static QVariantMap styleToMap(tui::Style s)
{
    return {{QStringLiteral("fg"), s.fg},
            {QStringLiteral("bg"), s.bg},
            {QStringLiteral("attrs"), int(s.attrs)}};
}

// -----------------------------------------------------------------------------

TuiItem::TuiItem(QObject* parent)
    : QObject(parent)
{
    m_ygNode = YGNodeNew();
    YGNodeSetContext(m_ygNode, this);
}

// -----------------------------------------------------------------------------

TuiItem::~TuiItem()
{
    // The screen refers to items: the one with the focus, the open overlays. It
    // has to know which of them are in this one, so before the tree falls apart.
    // findScreen() returns null once the screen itself is unwinding.
    if (TuiScreenBase* s = findScreen())
        s->itemDestroyed(this);

    // Remove from the m_children it is in before freeing the Yoga node.  Without
    // this, the parent's paintTree() / applyLayoutResults() would dereference a
    // dangling pointer after a dynamic item deletion.  Not through parent(): the
    // two need not be the same item.
    if (m_parentItem)
        m_parentItem->unlinkChild(this);
    // QObject deletes the children after this destructor, when m_children is gone.
    for (TuiItem* child : std::as_const(m_children))
        child->m_parentItem = nullptr;

    if (m_ygNode) {
        YGNodeRef owner = YGNodeGetOwner(m_ygNode);
        if (owner)
            YGNodeRemoveChild(owner, m_ygNode);
        YGNodeFree(m_ygNode);
    }
}

// -----------------------------------------------------------------------------

int TuiItem::x() const
{
    return m_x;
}

// -----------------------------------------------------------------------------

void TuiItem::setX(int v)
{
    if (m_explicitX && m_explicitXValue == v)
        return;
    m_explicitX = true;
    m_explicitXValue = v;
    if (m_complete) {
        YGNodeStyleSetPositionType(m_ygNode, YGPositionTypeAbsolute);
        YGNodeStyleSetPosition(m_ygNode, YGEdgeLeft, float(v));
        scheduleLayout();
    }
    if (m_x == v)
        return;
    m_x = m_seenX = v;
    emit xChanged();
}

// -----------------------------------------------------------------------------

int TuiItem::y() const
{
    return m_y;
}

// -----------------------------------------------------------------------------

void TuiItem::setY(int v)
{
    if (m_explicitY && m_explicitYValue == v)
        return;
    m_explicitY = true;
    m_explicitYValue = v;
    if (m_complete) {
        YGNodeStyleSetPositionType(m_ygNode, YGPositionTypeAbsolute);
        YGNodeStyleSetPosition(m_ygNode, YGEdgeTop, float(v));
        scheduleLayout();
    }
    if (m_y == v)
        return;
    m_y = m_seenY = v;
    emit yChanged();
}

// -----------------------------------------------------------------------------

int TuiItem::width() const
{
    return m_width;
}

// -----------------------------------------------------------------------------

void TuiItem::setWidth(int v)
{
    if (m_explicitWidth && m_explicitWidthValue == v)
        return;
    m_explicitWidth = true;
    m_explicitWidthValue = v;     // applyAttachedProps() gives it to the layout
    scheduleLayout();
    if (m_width == v)
        return;
    m_width = m_seenWidth = v;
    emit widthChanged();
}

// -----------------------------------------------------------------------------

int TuiItem::height() const
{
    return m_height;
}

// -----------------------------------------------------------------------------

void TuiItem::setHeight(int v)
{
    if (m_explicitHeight && m_explicitHeightValue == v)
        return;
    m_explicitHeight = true;
    m_explicitHeightValue = v;
    scheduleLayout();
    if (m_height == v)
        return;
    m_height = m_seenHeight = v;
    emit heightChanged();
}

// -----------------------------------------------------------------------------

bool TuiItem::isVisible() const
{
    return m_visible;
}

// -----------------------------------------------------------------------------

void TuiItem::setVisible(bool v)
{
    if (m_visible != v) {
        m_visible = v;
        if (m_ygNode)
            YGNodeStyleSetDisplay(m_ygNode, v ? YGDisplayFlex : YGDisplayNone);
        // The focus, if it was in here, moves with the next frame or key
        // (TuiScreenBase::recoverFocus): a container may show another page now.
        emit visibleChanged();
        scheduleLayout();
    }
}

// -----------------------------------------------------------------------------

bool TuiItem::focus() const
{
    return m_focus;
}

// -----------------------------------------------------------------------------

void TuiItem::setFocus(bool v)
{
    if (m_focus == v)
        return;
    m_focus = v;
    emit focusChanged();
    if (!m_complete)
        return;
    if (!v)
        scheduleRender();   // which gives the focus to another item, if this had it
    else if (TuiScreenBase* s = findScreen())
        s->requestFocus(this);
}

// -----------------------------------------------------------------------------

void TuiItem::forceActiveFocus()
{
    if (!m_focus) {
        m_focus = true;
        emit focusChanged();
    }
    if (TuiScreenBase* s = findScreen())
        s->requestFocus(this);
}

// -----------------------------------------------------------------------------

bool TuiItem::hasActiveFocus() const
{
    return m_activeFocus;
}

// -----------------------------------------------------------------------------

bool TuiItem::keyEvent(const tui::KeyEvent& e)
{
    // The item-level keyPressed signal stays (key, text); QML reads modifiers
    // from the Screen's lastModifiers property (see tui-modifier-display.qml).
    m_keyAccepted = false;
    emit keyPressed(int(e.key), e.text);
    return m_keyAccepted;
}

// -----------------------------------------------------------------------------

void TuiItem::acceptKey()
{
    m_keyAccepted = true;
}

// -----------------------------------------------------------------------------

void TuiItem::childEvent(QChildEvent* event)
{
    if (event->type() == QEvent::ChildAdded) {
        if (auto* item = qobject_cast<TuiItem*>(event->child())) {
            if (!m_children.contains(item))
                insertChild(m_children.size(), item);
        }
    } else if (event->type() == QEvent::ChildRemoved) {
        // Comes from the destructor of the child too, when it is no TuiItem any
        // more (and in no list any more): compare pointers, do not cast.
        for (TuiItem* item : std::as_const(m_children)) {
            if (static_cast<QObject*>(item) == event->child()) {
                unlinkChild(item);
                break;
            }
        }
    }
}

// -----------------------------------------------------------------------------

bool TuiItem::clipsChildren() const
{
    return false;
}

// -----------------------------------------------------------------------------

bool TuiItem::acceptsTab() const
{
    return m_acceptsTab;
}

// -----------------------------------------------------------------------------

void TuiItem::setAcceptsTab(bool v)
{
    if (m_acceptsTab == v)
        return;
    m_acceptsTab = v;
    emit acceptsTabChanged();
}

// -----------------------------------------------------------------------------

bool TuiItem::isOverlay() const
{
    return false;
}

// -----------------------------------------------------------------------------

void TuiItem::translateSubtree(int dx, int dy)
{
    m_x += dx;
    m_y += dy;
    if (clipsChildren())
        return;   // positions in it are relative to its content
    for (TuiItem* child : m_children)
        child->translateSubtree(dx, dy);
}

// -----------------------------------------------------------------------------

int TuiItem::contentScrollX() const
{
    return 0;
}

// -----------------------------------------------------------------------------

int TuiItem::contentScrollY() const
{
    return 0;
}

// -----------------------------------------------------------------------------

bool TuiItem::cursorInfo(int& col, int& row, int& shapeCode) const
{
    if (m_cursorInfoExplicit && m_cursorScreenCol >= 0 && m_cursorScreenRow >= 0) {
        col = m_cursorScreenCol;
        row = m_cursorScreenRow;
        shapeCode = m_cursorShape;
        return true;
    }
    return false;
}

// -----------------------------------------------------------------------------

int TuiItem::cursorScreenCol() const
{
    return m_cursorScreenCol;
}

// -----------------------------------------------------------------------------

void TuiItem::setCursorScreenCol(int v)
{
    if (m_cursorScreenCol == v && m_cursorInfoExplicit)
        return;
    m_cursorScreenCol = v;
    m_cursorInfoExplicit = true;
    emit cursorScreenColChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiItem::cursorScreenRow() const
{
    return m_cursorScreenRow;
}

// -----------------------------------------------------------------------------

void TuiItem::setCursorScreenRow(int v)
{
    if (m_cursorScreenRow == v && m_cursorInfoExplicit)
        return;
    m_cursorScreenRow = v;
    m_cursorInfoExplicit = true;
    emit cursorScreenRowChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiItem::cursorShape() const
{
    return m_cursorShape;
}

// -----------------------------------------------------------------------------

void TuiItem::setCursorShape(int v)
{
    if (m_cursorShape == v && m_cursorInfoExplicit)
        return;
    m_cursorShape = v;
    m_cursorInfoExplicit = true;
    emit cursorShapeChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

bool TuiItem::hardwareCursorActive() const
{
    TuiScreenBase* screen = findScreen();
    if (!screen || !screen->hardwareCursor())
        return false;
    // Walk ancestors up to (not including) the screen.  A virtual-surface
    // container (clipsChildren) renders this item into its own buffer with
    // buffer-local coordinates, so the hardware cursor can't be placed.
    for (QObject* p = parent(); p; p = p->parent()) {
        if (p == screen)
            break;
        auto* item = qobject_cast<TuiItem*>(p);
        if (!item)
            break;
        if (item->clipsChildren())
            return false;
        if (item->isOverlay())
            break;   // on the screen itself, wherever it is declared
    }
    return true;
}

// -----------------------------------------------------------------------------

bool TuiItem::border() const
{
    return m_border;
}

// -----------------------------------------------------------------------------

void TuiItem::setBorder(bool v)
{
    if (m_border == v)
        return;
    m_border = v;
    // The ring of cells the box is drawn in. `padding` comes on top.
    YGNodeStyleSetBorder(m_ygNode, YGEdgeAll, v ? 1.0f : 0.0f);
    emit borderChanged();
    scheduleLayout();
}

// -----------------------------------------------------------------------------

QString TuiItem::borderTitle() const
{
    return m_borderTitle;
}

// -----------------------------------------------------------------------------

void TuiItem::setBorderTitle(const QString& v)
{
    if (m_borderTitle == v)
        return;
    m_borderTitle = v;
    emit borderTitleChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiItem::borderFg() const
{
    return m_borderFg;
}

// -----------------------------------------------------------------------------

void TuiItem::setBorderFg(int v)
{
    if (m_borderFg == v)
        return;
    m_borderFg = v;
    emit borderFgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiItem::borderBg() const
{
    return m_borderBg;
}

// -----------------------------------------------------------------------------

void TuiItem::setBorderBg(int v)
{
    if (m_borderBg == v)
        return;
    m_borderBg = v;
    emit borderBgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

QVariant TuiItem::mouseEnabled() const
{
    switch (m_mousePolicy) {
    case MouseOn:  return QStringLiteral("on");
    case MouseOff: return QStringLiteral("off");
    default:       return QStringLiteral("inherit");
    }
}

// -----------------------------------------------------------------------------

void TuiItem::setMouseEnabled(const QVariant& v)
{
    // Accept the canonical "on"/"off"/"inherit" strings plus bool aliases
    // (true -> on, false -> off), so `mouseEnabled: true` keeps working.
    MousePolicy p = MouseInherit;
    if (v.typeId() == QMetaType::Bool) {
        p = v.toBool() ? MouseOn : MouseOff;
    } else {
        const QString s = v.toString().trimmed().toLower();
        if (s == QLatin1String("on") || s == QLatin1String("true") || s == QLatin1String("1"))
            p = MouseOn;
        else if (s == QLatin1String("off") || s == QLatin1String("false") || s == QLatin1String("0"))
            p = MouseOff;
        else
            p = MouseInherit;
    }
    if (m_mousePolicy == p)
        return;
    m_mousePolicy = p;
    emit mouseEnabledChanged();
}

// -----------------------------------------------------------------------------

bool TuiItem::effectiveMouseEnabled() const
{
    // "off" cascades: an explicitly disabled item or any disabled ancestor
    // disables the whole subtree (matches Qt's `enabled` semantics).
    for (const TuiItem* it = this; it;
         it = qobject_cast<const TuiItem*>(it->parent()))
        if (it->m_mousePolicy == MouseOff)
            return false;
    // "on" is per-item: it participates regardless of mode, but does NOT
    // propagate down to "inherit" descendants (an unmarked Label inside an
    // enabled container stays transparent, so clicks fall through to it).
    if (m_mousePolicy == MouseOn)
        return true;
    // "inherit": defer to the app-wide policy.  Implicit => participate.
    const TuiScreenBase* scr = findScreen();
    return scr && scr->mouseMode() == TuiScreenBase::Implicit;
}

// -----------------------------------------------------------------------------

void TuiItem::setTheme(TuiTheme* t)
{
    if (m_theme == t)
        return;
    if (m_theme)
        disconnect(m_theme, nullptr, this, nullptr);
    m_theme = t;
    m_themeHold = tui::holdForScript(this, t);
    // A live palette edit (e.g. a runtime theme swap) repaints the subtree.
    if (m_theme)
        connect(m_theme, &TuiTheme::changed, this, [this] { scheduleRender(); });
    emit themeChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

void TuiItem::setSkin(TuiSkin* s)
{
    if (m_skin == s)
        return;
    if (m_skin)
        disconnect(m_skin, nullptr, this, nullptr);
    m_skin = s;
    m_skinHold = tui::holdForScript(this, s);
    // A live skin edit (a runtime re-skin) repaints the subtree, same idiom as
    // setTheme; instantiation/swapping is a later resolver's job.
    if (m_skin)
        connect(m_skin, &TuiSkin::changed, this, [this] { scheduleRender(); });
    emit skinChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

QQmlComponent* TuiItem::resolveSkin(const QString& name) const
{
    for (const TuiItem* it = this; it;
         it = qobject_cast<const TuiItem*>(it->parent())) {
        if (it->m_skin)
            return it->m_skin->resolve(name);
    }
    return nullptr;
}

// -----------------------------------------------------------------------------
// Content-size + flex-container styling (folded in from Paintable)

int TuiItem::contentWidth() const
{
    return m_contentWidth;
}

// -----------------------------------------------------------------------------

void TuiItem::setContentWidth(int v)
{
    if (m_contentWidth == v)
        return;
    m_contentWidth = v;
    if (v >= 0)
        m_usesContentMeasure = true;
    updateMeasureFunc();
    emit contentWidthChanged();
    scheduleLayout();
}

// -----------------------------------------------------------------------------

int TuiItem::contentHeight() const
{
    return m_contentHeight;
}

// -----------------------------------------------------------------------------

void TuiItem::setContentHeight(int v)
{
    if (m_contentHeight == v)
        return;
    m_contentHeight = v;
    if (v >= 0)
        m_usesContentMeasure = true;
    updateMeasureFunc();
    emit contentHeightChanged();
    scheduleLayout();
}

// -----------------------------------------------------------------------------

TuiAttached::FlexDirection TuiItem::flexDirection() const
{
    return m_flexDirection;
}

// -----------------------------------------------------------------------------

void TuiItem::setFlexDirection(TuiAttached::FlexDirection v)
{
    m_flexDirectionSet = true;
    if (m_flexDirection == v)
        return;
    m_flexDirection = v;
    m_flexConfigured = true;
    applyFlexStyle();
    emit flexDirectionChanged();
    scheduleLayout();
}

// -----------------------------------------------------------------------------

float TuiItem::spacing() const
{
    return m_spacing;
}

// -----------------------------------------------------------------------------

void TuiItem::setSpacing(float v)
{
    if (qFuzzyCompare(1.0f + m_spacing, 1.0f + v))
        return;
    m_spacing = v;
    m_flexConfigured = true;
    applyFlexStyle();
    emit spacingChanged();
    scheduleLayout();
}

// -----------------------------------------------------------------------------

float TuiItem::padding() const
{
    return m_padding;
}

// -----------------------------------------------------------------------------

void TuiItem::setPadding(float v)
{
    if (qFuzzyCompare(1.0f + m_padding, 1.0f + v))
        return;
    m_padding = v;
    m_flexConfigured = true;
    applyFlexStyle();
    emit paddingChanged();
    scheduleLayout();
}

// -----------------------------------------------------------------------------

TuiAttached::Justify TuiItem::justifyContent() const
{
    return m_justifyContent;
}

// -----------------------------------------------------------------------------

void TuiItem::setJustifyContent(TuiAttached::Justify v)
{
    if (m_justifyContent == v)
        return;
    m_justifyContent = v;
    m_flexConfigured = true;
    applyFlexStyle();
    emit justifyContentChanged();
    scheduleLayout();
}

// -----------------------------------------------------------------------------

TuiAttached::Align TuiItem::alignItems() const
{
    return m_alignItems;
}

// -----------------------------------------------------------------------------

void TuiItem::setAlignItems(TuiAttached::Align v)
{
    if (m_alignItems == v)
        return;
    m_alignItems = v;
    m_flexConfigured = true;
    applyFlexStyle();
    emit alignItemsChanged();
    scheduleLayout();
}

// -----------------------------------------------------------------------------

TuiAttached::FlexWrap TuiItem::flexWrap() const
{
    return m_flexWrap;
}

// -----------------------------------------------------------------------------

void TuiItem::setFlexWrap(TuiAttached::FlexWrap v)
{
    if (m_flexWrap == v)
        return;
    m_flexWrap = v;
    m_flexConfigured = true;
    applyFlexStyle();
    emit flexWrapChanged();
    scheduleLayout();
}

// -----------------------------------------------------------------------------

void TuiItem::presetFlex(TuiAttached::FlexDirection direction, TuiAttached::FlexWrap wrap,
                         TuiAttached::Align alignItems)
{
    m_flexDirection = direction;
    m_flexWrap = wrap;
    m_alignItems = alignItems;
    applyFlexStyle();
}

// -----------------------------------------------------------------------------

void TuiItem::applyFlexStyle()
{
    YGNodeRef n = yogaNode();
    YGNodeStyleSetFlexDirection(n, static_cast<YGFlexDirection>(m_flexDirection));
    YGNodeStyleSetGap(n, YGGutterAll, m_spacing);
    YGNodeStyleSetPadding(n, YGEdgeAll, m_padding);
    YGNodeStyleSetJustifyContent(n, static_cast<YGJustify>(m_justifyContent));
    YGNodeStyleSetAlignItems(n, static_cast<YGAlign>(m_alignItems));
    YGNodeStyleSetFlexWrap(n, static_cast<YGWrap>(m_flexWrap));
}

// -----------------------------------------------------------------------------

void TuiItem::updateMeasureFunc()
{
    if (!m_usesContentMeasure)
        return;
    YGNodeRef n = yogaNode();
    bool wantMeasure = childCount() == 0 &&
                       (m_contentWidth >= 0 || m_contentHeight >= 0);
    if (wantMeasure) {
        YGNodeSetMeasureFunc(n, itemContentMeasure);
        YGNodeMarkDirty(n);
    } else {
        YGNodeSetMeasureFunc(n, nullptr);
    }
}

// -----------------------------------------------------------------------------

tui::Style TuiItem::roleStyle(tui::Role role) const
{
    tui::Style out;  // all unset
    for (const TuiItem* it = this; it;
         it = qobject_cast<const TuiItem*>(it->parent())) {
        if (!it->m_theme)
            continue;
        tui::Style s = it->m_theme->resolved(role);
        if (out.fg < 0)
            out.fg = s.fg;
        if (out.bg < 0)
            out.bg = s.bg;
        out.attrs |= s.attrs;
        // An isolated theme stops the cascade: still-unset fields fall to the
        // terminal default rather than inheriting from a further ancestor.
        if (!it->m_theme->inherit())
            break;
    }
    return out;
}

// -----------------------------------------------------------------------------

tui::Style TuiItem::themed(tui::Role role, int fg, int bg, int attrs) const
{
    tui::Style s = roleStyle(role);
    if (fg >= 0)
        s.fg = fg;
    if (bg >= 0)
        s.bg = bg;
    s.attrs |= attrs;
    return s;
}

// -----------------------------------------------------------------------------

tui::Style TuiItem::focusStyle(tui::Style s) const
{
    tui::Style f = roleStyle(tui::Role::Focus);
    if (f.fg >= 0)
        s.fg = f.fg;
    if (f.bg >= 0)
        s.bg = f.bg;
    // Defined Focus role wins as-is (its attrs may legitimately be 0 for a
    // pure bg highlight); an entirely undefined role keeps the old reverse.
    bool defined = (f.fg >= 0 || f.bg >= 0 || f.attrs != 0);
    s.attrs |= defined ? f.attrs : int(tui::AttrReverse);
    return s;
}

// -----------------------------------------------------------------------------

tui::Style TuiItem::secondaryStyle(tui::Role role, tui::Style base) const
{
    tui::Style sec = roleStyle(role);
    tui::Style out;
    out.fg    = sec.fg >= 0 ? sec.fg : base.fg;
    out.bg    = sec.bg >= 0 ? sec.bg : base.bg;
    out.attrs = base.attrs | sec.attrs;
    return out;
}

// -----------------------------------------------------------------------------

tui::Style TuiItem::mutedStyle(tui::Style base) const
{
    tui::Style mu = roleStyle(tui::Role::Muted);
    tui::Style out;
    out.fg = mu.fg >= 0 ? mu.fg : base.fg;
    out.bg = mu.bg >= 0 ? mu.bg : base.bg;
    // Muted attrs win; if the role has none, fall back to base attrs, and
    // if both are zero apply AttrDim (the historical default for "dimmed"
    // content like placeholders and empty tracks).
    out.attrs = mu.attrs ? mu.attrs
               : (base.attrs ? base.attrs : int(tui::AttrDim));
    return out;
}

// -----------------------------------------------------------------------------

QString TuiItem::glyphPreset(tui::Glyph g) const
{
    for (const TuiItem* it = this; it;
         it = qobject_cast<const TuiItem*>(it->parent())) {
        if (!it->m_theme)
            continue;
        QString p = it->m_theme->glyphPreset(g);
        if (!p.isEmpty())
            return p;
        if (!it->m_theme->inherit())
            break;
    }
    return {};  // built-in default preset
}

// -----------------------------------------------------------------------------

bool TuiItem::unicodeGlyphs() const
{
    for (const TuiItem* it = this; it;
         it = qobject_cast<const TuiItem*>(it->parent())) {
        if (!it->m_theme)
            continue;
        if (it->m_theme->unicodeSet())
            return it->m_theme->unicodeValue();
        if (!it->m_theme->inherit())
            break;
    }
    return tui::detectUnicodeFromEnv();
}

// -----------------------------------------------------------------------------

tui::BorderGlyphs TuiItem::resolvedBorderGlyphs() const
{
    return tui::borderGlyphs(glyphPreset(tui::Glyph::Border), unicodeGlyphs());
}

// -----------------------------------------------------------------------------
// QML-facing resolver bridge implementations

QVariantMap TuiItem::resolveRole(const QString& roleName) const
{
    return styleToMap(roleStyle(roleFromName(roleName)));
}

// -----------------------------------------------------------------------------

QVariantMap TuiItem::resolveThemed(const QString& roleName, int fg, int bg, int attrs) const
{
    return styleToMap(themed(roleFromName(roleName), fg, bg, attrs));
}

// -----------------------------------------------------------------------------

QVariantMap TuiItem::resolveFocus(const QVariantMap& baseStyle) const
{
    return styleToMap(focusStyle(TuiTheme::parseMap(baseStyle)));
}

// -----------------------------------------------------------------------------

QVariantMap TuiItem::resolveSecondary(const QString& roleName, const QVariantMap& baseStyle) const
{
    return styleToMap(secondaryStyle(roleFromName(roleName), TuiTheme::parseMap(baseStyle)));
}

// -----------------------------------------------------------------------------

QVariantMap TuiItem::resolveMuted(const QVariantMap& baseStyle) const
{
    return styleToMap(mutedStyle(TuiTheme::parseMap(baseStyle)));
}

// -----------------------------------------------------------------------------

QString TuiItem::resolvedButtonOpen() const
{
    return tui::buttonOpen(glyphPreset(tui::Glyph::Button), unicodeGlyphs());
}

// -----------------------------------------------------------------------------

QString TuiItem::resolvedButtonClose() const
{
    return tui::buttonClose(glyphPreset(tui::Glyph::Button), unicodeGlyphs());
}

// -----------------------------------------------------------------------------

QString TuiItem::resolvedToggleOn() const
{
    return tui::toggleOn(glyphPreset(tui::Glyph::Toggle), unicodeGlyphs());
}

// -----------------------------------------------------------------------------

QString TuiItem::resolvedToggleOff() const
{
    return tui::toggleOff(glyphPreset(tui::Glyph::Toggle), unicodeGlyphs());
}

// -----------------------------------------------------------------------------

QString TuiItem::resolvedMarker() const
{
    return tui::marker(glyphPreset(tui::Glyph::Marker), unicodeGlyphs());
}

// -----------------------------------------------------------------------------

int TuiItem::resolvedScrollbarThumb() const
{
    return int(tui::scrollbarThumb(glyphPreset(tui::Glyph::Scrollbar), unicodeGlyphs()));
}

// -----------------------------------------------------------------------------

void TuiItem::mousePressEvent(TuiMouseEvent* ev)
{
    emit pressed(ev);
}

// -----------------------------------------------------------------------------

void TuiItem::mouseReleaseEvent(TuiMouseEvent* ev)
{
    emit released(ev);
}

// -----------------------------------------------------------------------------

void TuiItem::mouseMoveEvent(TuiMouseEvent* ev)
{
    emit positionChanged(ev);
}

// -----------------------------------------------------------------------------

void TuiItem::wheelEvent(TuiMouseEvent* ev)
{
    // Who does nothing with the wheel leaves it to the ScrollView it is in.
    static const QMetaMethod signal = QMetaMethod::fromSignal(&TuiItem::wheel);
    if (isSignalConnected(signal))
        emit wheel(ev);
    else
        ev->setAccepted(false);
}

// -----------------------------------------------------------------------------

void TuiItem::setActiveFocusInternal(bool v)
{
    if (m_activeFocus == v)
        return;
    m_activeFocus = v;
    emit activeFocusChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

QQmlListProperty<QObject> TuiItem::data()
{
    return {this, this, &appendData, nullptr, nullptr, nullptr};
}

// -----------------------------------------------------------------------------

QQmlListProperty<QObject> TuiItem::resources()
{
    return {this, this, nullptr, &resourceCountCb, &resourceAtCb, nullptr};
}

// -----------------------------------------------------------------------------

QQmlListProperty<TuiItem> TuiItem::children()
{
    return {this, this, &appendChild, &childCountCb, &childAtCb, nullptr};
}

// -----------------------------------------------------------------------------

int TuiItem::childCount() const
{
    return m_children.size();
}

// -----------------------------------------------------------------------------

TuiItem* TuiItem::childAt(int i) const
{
    return m_children.at(i);
}

// -----------------------------------------------------------------------------

int TuiItem::authorChildCount() const
{
    int n = 0;
    for (auto* c : m_children)
        if (!c->m_internal)
            ++n;
    return n;
}

// -----------------------------------------------------------------------------

TuiItem* TuiItem::authorChildAt(int i) const
{
    int seen = 0;
    for (auto* c : m_children) {
        if (!c->m_internal) {
            if (seen == i)
                return c;
            ++seen;
        }
    }
    return nullptr;
}

// -----------------------------------------------------------------------------

void TuiItem::adopt(TuiItem* child)
{
    if (!child || child == this || m_children.contains(child))
        return;
    for (const QObject* p = parent(); p; p = p->parent()) {
        if (p == child) {
            qWarning("Tui: an item cannot adopt an item that it is in");
            return;
        }
    }
    // Refuse a cross-screen reparent: a child already rooted in another Screen's
    // tree carries that screen's focus/mouse/overlay bookkeeping and its
    // terminal, and must not be yanked into this one. A dynamically created
    // item (the createObject(parent) case this was built for) has no screen
    // yet, so the guard never trips on the intended path.
    if (TuiScreenBase* theirs = child->findScreen()) {
        if (theirs != findScreen())
            return;
    }
    child->setParent(this);   // childEvent() inserts it, if the parent is new
    if (!m_children.contains(child))
        insertChild(m_children.size(), child);
}

// -----------------------------------------------------------------------------

void TuiItem::insertChild(int index, TuiItem* child)
{
    if (!child || child == this)
        return;
    if (child->m_parentItem == this && m_children.indexOf(child) < index)
        --index;
    if (child->m_parentItem)
        child->m_parentItem->unlinkChild(child);

    if (m_complete)
        prepareForChild();
    index = qBound(0, index, m_children.size());
    m_children.insert(index, child);
    child->m_parentItem = this;
    childInserted(child);
    if (m_complete) {
        YGNodeInsertChild(yogaContentNode(), child->m_ygNode, index);
        setupAppearance();
        for (const TuiItem* it = this; it; it = qobject_cast<const TuiItem*>(it->parent())) {
            if (it->m_skin) {
                child->setupLateAppearances();
                break;
            }
        }
        scheduleLayout();
    }
}

// -----------------------------------------------------------------------------

void TuiItem::unlinkChild(TuiItem* child)
{
    const int index = m_children.indexOf(child);
    if (index < 0)
        return;
    if (TuiScreenBase* s = findScreen())
        s->itemUnlinked(child, this, index);
    m_children.removeAt(index);
    child->m_parentItem = nullptr;
    if (YGNodeRef owner = YGNodeGetOwner(child->m_ygNode))
        YGNodeRemoveChild(owner, child->m_ygNode);
    childRemoved(child);
    if (m_complete)
        updateMeasureFunc();   // a leaf again
    scheduleLayout();
}

// -----------------------------------------------------------------------------

void TuiItem::prepareForChild()
{
    if (YGNodeHasMeasureFunc(yogaContentNode()))
        YGNodeSetMeasureFunc(yogaContentNode(), nullptr);
}

// -----------------------------------------------------------------------------

void TuiItem::classBegin() {}

// -----------------------------------------------------------------------------

void TuiItem::componentComplete()
{
    m_complete = true;
    syncYogaChildren();
    if (m_explicitX || m_explicitY) {
        YGNodeStyleSetPositionType(m_ygNode, YGPositionTypeAbsolute);
        if (m_explicitX)
            YGNodeStyleSetPosition(m_ygNode, YGEdgeLeft, float(m_explicitXValue));
        if (m_explicitY)
            YGNodeStyleSetPosition(m_ygNode, YGEdgeTop, float(m_explicitYValue));
    }
    if (m_flexConfigured)
        applyFlexStyle();
    updateMeasureFunc();
    applyAttachedProps();
    // Model-B: create the appearance delegate last, after this item's own
    // layout config is in place (so the appearance child / author children lay
    // out correctly).
    setupAppearance();
}

// -----------------------------------------------------------------------------

void TuiItem::engageContainerLayout()
{
    // A measured Yoga node cannot have children; drop the measure func and flow
    // the appearance child (and any author children) horizontally.  Clearing a
    // node that has no measure func is a harmless no-op (e.g. Input).
    YGNodeSetMeasureFunc(yogaNode(), nullptr);
    if (!m_flexDirectionSet)
        m_flexDirection = TuiAttached::Row;
    YGNodeStyleSetFlexDirection(yogaNode(), static_cast<YGFlexDirection>(m_flexDirection));
}

// -----------------------------------------------------------------------------

// Set on the Component of a skin that is a plain widget of the kind it is for,
// `Button: Component { Button {} }`: the way to say that the widget keeps the look
// it has without a skin.
static const char kOwnLook[] = "_tui_ownLook";

QQmlComponent* TuiItem::skinComponent() const
{
    const QString role = skinRoleName();
    if (role.isEmpty())
        return nullptr;
    QQmlComponent* comp = resolveSkin(role);
    if (!comp || comp->property(kOwnLook).toBool())
        return nullptr;
    // A widget in the look that this very component made: again and again.
    for (const TuiItem* it = this; it; it = qobject_cast<const TuiItem*>(it->parent()))
        if (it->m_skinComponent == comp)
            return nullptr;
    return comp;
}

// -----------------------------------------------------------------------------

TuiItem* TuiItem::beginSkinAppearance(QQmlComponent* comp)
{
    // The skin's QML reads the widget's live state as `host`.
    auto* ctx = new QQmlContext(tui::contextFor(comp, this));
    auto* host = new TuiSkinHost(this);
    ctx->setContextObject(host);
    QObject* obj = comp->beginCreate(ctx);
    if (!obj) {
        delete ctx;
        delete host;
        return nullptr;
    }
    ctx->setParent(obj);
    host->setParent(obj);
    auto* app = qobject_cast<TuiItem*>(obj);
    if (app && app->skinRoleName() != skinRoleName())
        return app;
    if (app)
        comp->setProperty(kOwnLook, true);
    comp->completeCreate();
    delete obj;
    return nullptr;
}

// -----------------------------------------------------------------------------

// The look of a widget that has children, and no skin: beside them, as an item.
class TuiCppLook : public TuiItem {
public:
    explicit TuiCppLook(TuiItem* host) : TuiItem(host), m_host(host)
    {
        useLookMeasure();
        if (host->lookFills())
            YGNodeStyleSetFlexGrow(yogaNode(), 1.0f);
    }

    YGSize measureLook(const tui::MeasureConstraint& c) override { return m_host->measureLook(c); }

    void paint(tui::CellBuffer& buf, tui::ColorTier) override
    {
        if (isVisible() && width() > 0 && height() > 0)
            m_host->drawLook(beginPaint(buf));
    }

private:
    TuiItem* m_host;
};

// -----------------------------------------------------------------------------

void TuiItem::setupAppearance()
{
    if (m_appearance || m_settingUpAppearance || skinRoleName().isEmpty())
        return;

    const QScopedValueRollback guard(m_settingUpAppearance, true);
    QQmlComponent* comp = skinComponent();
    TuiItem* app = comp ? beginSkinAppearance(comp) : nullptr;
    if (app) {
        engageContainerLayout();
        app->m_skinComponent = comp;
        app->setParent(this);
        insertChild(0, app);
        comp->completeCreate();
        QQmlEngine::setObjectOwnership(app, QQmlEngine::CppOwnership);
    } else if (authorChildCount() > 0) {
        engageContainerLayout();
        app = new TuiCppLook(this);
        insertChild(0, app);
        m_cppApp = app;
    }
    if (!app)
        return;

    m_appearance = app;
    app->setInternal(true);
    app->setMouseEnabled(QVariant(QStringLiteral("off")));  // clicks fall through
    lookChanged();
}

// -----------------------------------------------------------------------------

void TuiItem::setupLateAppearances()
{
    if (!m_complete)
        return;    // componentComplete() is still to come
    if ((!m_appearance || m_cppApp) && skinComponent()) {
        if (TuiItem* old = std::exchange(m_cppApp, nullptr)) {
            m_appearance = nullptr;
            unlinkChild(old);
            old->deleteLater();
        }
        setupAppearance();
    }
    const QVector<TuiItem*> children = m_children;
    for (TuiItem* child : children)
        if (!child->m_internal)
            child->setupLateAppearances();
}

// -----------------------------------------------------------------------------

static YGSize lookMeasure(YGNodeConstRef node, float availW, YGMeasureMode wMode,
                          float availH, YGMeasureMode hMode)
{
    auto* item = static_cast<TuiItem*>(YGNodeGetContext(node));
    return item ? item->measureLook({availW, wMode, availH, hMode}) : YGSize{0, 0};
}

void TuiItem::useLookMeasure()
{
    YGNodeSetMeasureFunc(m_ygNode, lookMeasure);
}

// -----------------------------------------------------------------------------

void TuiItem::lookChanged()
{
    // Yoga aborts the process over a dirty mark on a node without a measure function.
    // The look of a skin measures itself.
    YGNodeRef node = m_appearance ? (m_cppApp ? m_cppApp->m_ygNode : nullptr) : m_ygNode;
    if (node && YGNodeHasMeasureFunc(node))
        YGNodeMarkDirty(node);
    scheduleLayout();
}

// -----------------------------------------------------------------------------

QRect TuiItem::contentRect() const
{
    const auto inset = [this](YGEdge edge) {
        return int(YGNodeLayoutGetBorder(m_ygNode, edge) + YGNodeLayoutGetPadding(m_ygNode, edge));
    };
    const int left = inset(YGEdgeLeft), top = inset(YGEdgeTop);
    return QRect(m_x + left, m_y + top, qMax(0, m_width - left - inset(YGEdgeRight)),
                 qMax(0, m_height - top - inset(YGEdgeBottom)));
}

// -----------------------------------------------------------------------------

QRect TuiItem::lookRect() const
{
    const QRect area = contentRect();
    return m_appearance ? m_appearance->contentRect().intersected(area) : area;
}

// -----------------------------------------------------------------------------

bool TuiItem::isLeftPress(TuiMouseEvent* ev)
{
    if (ev->button() == 0)
        return true;
    static const QMetaMethod signal = QMetaMethod::fromSignal(&TuiItem::pressed);
    if (isSignalConnected(signal))
        emit pressed(ev);
    else
        ev->setAccepted(false);
    return false;
}

// -----------------------------------------------------------------------------

TuiPainter* TuiItem::beginPaint(tui::CellBuffer& buf)
{
    return beginPaint(buf, QRect(m_x, m_y, m_width, m_height));
}

// -----------------------------------------------------------------------------

TuiPainter* TuiItem::beginPaint(tui::CellBuffer& buf, const QRect& area)
{
    m_painter.retarget(&buf, area.x(), area.y(), area.width(), area.height());
    return &m_painter;
}

// -----------------------------------------------------------------------------

void TuiItem::paint(tui::CellBuffer& buf, tui::ColorTier)
{
    if (!isVisible() || width() <= 0 || height() <= 0)
        return;
    if (skinRoleName().isEmpty()) {
        emit paintRequested(beginPaint(buf));
        return;
    }
    const QRect area = contentRect();
    if (!m_appearance && !area.isEmpty())
        drawLook(beginPaint(buf, area));
}

// -----------------------------------------------------------------------------

void TuiItem::appendData(QQmlListProperty<QObject>* list, QObject* obj)
{
    auto* self = static_cast<TuiItem*>(list->data);
    if (auto* item = qobject_cast<TuiItem*>(obj)) {
        appendItem(self, item);
    } else if (obj) {
        self->m_resources.append(obj);
    }
}

// -----------------------------------------------------------------------------

void TuiItem::appendChild(QQmlListProperty<TuiItem>* list, TuiItem* item)
{
    appendItem(static_cast<TuiItem*>(list->data), item);
}

// -----------------------------------------------------------------------------

void TuiItem::appendItem(TuiItem* self, TuiItem* item)
{
    if (!item || item->m_parentItem == self)
        return;
    if (self->m_complete) {
        self->adopt(item);
        return;
    }
    // Under construction: the QML engine has set the QObject parent, and
    // componentComplete() builds the layout tree. Subclasses pick up their first
    // children there as well, not in insertChild().
    if (item->m_parentItem)
        item->m_parentItem->unlinkChild(item);
    self->m_children.append(item);
    item->m_parentItem = self;
    self->childInserted(item);
}

// -----------------------------------------------------------------------------

qsizetype TuiItem::childCountCb(QQmlListProperty<TuiItem>* list)
{
    return static_cast<TuiItem*>(list->data)->authorChildCount();
}

// -----------------------------------------------------------------------------

TuiItem* TuiItem::childAtCb(QQmlListProperty<TuiItem>* list, qsizetype index)
{
    return static_cast<TuiItem*>(list->data)->authorChildAt(index);
}

// -----------------------------------------------------------------------------

qsizetype TuiItem::resourceCountCb(QQmlListProperty<QObject>* list)
{
    return static_cast<TuiItem*>(list->data)->m_resources.size();
}

// -----------------------------------------------------------------------------

QObject* TuiItem::resourceAtCb(QQmlListProperty<QObject>* list, qsizetype index)
{
    return static_cast<TuiItem*>(list->data)->m_resources.at(index);
}

// -----------------------------------------------------------------------------

TuiScreenBase* TuiItem::findScreen() const
{
    const QObject* p = this;
    while (p) {
        if (auto* s = qobject_cast<const TuiScreenBase*>(p))
            return const_cast<TuiScreenBase*>(s);
        p = p->parent();
    }
    return nullptr;
}

// -----------------------------------------------------------------------------

void TuiItem::scheduleRender()
{
    if (TuiScreenBase* s = findScreen())
        s->scheduleRender();
}

// -----------------------------------------------------------------------------

void TuiItem::scheduleLayout()
{
    scheduleRender();
}

// -----------------------------------------------------------------------------

void TuiItem::syncYogaChildren()
{
    YGNodeRef container = yogaContentNode();
    if (!container)
        return;
    YGNodeRemoveAllChildren(container);
    if (m_children.isEmpty())
        return;
    if (YGNodeHasMeasureFunc(container))
        YGNodeSetMeasureFunc(container, nullptr);
    for (int i = 0; i < m_children.size(); ++i)
        YGNodeInsertChild(container, m_children[i]->m_ygNode, i);
}

// -----------------------------------------------------------------------------

void TuiItem::takeLayoutRect()
{
    // Yoga gives positions relative to the parent node. Convert to absolute
    // by adding the parent's already-computed absolute position.
    m_x = int(YGNodeLayoutGetLeft(m_ygNode)) + (m_parentItem ? m_parentItem->m_x : 0);
    m_y = int(YGNodeLayoutGetTop(m_ygNode)) + (m_parentItem ? m_parentItem->m_y : 0);
    m_width = int(YGNodeLayoutGetWidth(m_ygNode));
    m_height = int(YGNodeLayoutGetHeight(m_ygNode));
}

// -----------------------------------------------------------------------------

void TuiItem::applyLayoutResults()
{
    if (!m_visible)
        return;    // has no size in the layout
    takeLayoutRect();
    for (auto* child : m_children)
        child->applyLayoutResults();
}

// -----------------------------------------------------------------------------

int TuiItem::takeGeometryChanges()
{
    const int changes = (m_x != m_seenX ? 1 : 0) | (m_y != m_seenY ? 2 : 0)
        | (m_width != m_seenWidth ? 4 : 0) | (m_height != m_seenHeight ? 8 : 0);
    m_seenX = m_x;
    m_seenY = m_y;
    m_seenWidth = m_width;
    m_seenHeight = m_height;
    return changes;
}

// -----------------------------------------------------------------------------

void TuiItem::emitGeometryChanges(int changes)
{
    if (changes & 1)
        emit xChanged();
    if (changes & 2)
        emit yChanged();
    if (changes & 4)
        emit widthChanged();
    if (changes & 8)
        emit heightChanged();
}

// -----------------------------------------------------------------------------
// Setters for a size that may be "auto" or "none".

static void setWidth(YGNodeRef n, YGValue v)
{
    if (v.unit == YGUnitPoint)
        YGNodeStyleSetWidth(n, v.value);
    else
        YGNodeStyleSetWidthAuto(n);
}

static void setHeight(YGNodeRef n, YGValue v)
{
    if (v.unit == YGUnitPoint)
        YGNodeStyleSetHeight(n, v.value);
    else
        YGNodeStyleSetHeightAuto(n);
}

static float pointsOrNone(float hint, YGValue own = YGValueUndefined)
{
    if (hint > 0)
        return hint;
    return own.unit == YGUnitPoint ? own.value : YGUndefined;
}

// -----------------------------------------------------------------------------

void TuiItem::applyAttachedProps()
{
    // Before every layout: work the whole style out from what holds now, so that a
    // Tui.* property that is taken back leaves nothing behind. Each value is set
    // once: Yoga lays out again whatever has a style that changed.
    YGNodeRef n = m_ygNode;
    if (!m_ownStyle)
        m_ownStyle = OwnStyle{YGNodeStyleGetFlexGrow(n), YGNodeStyleGetFlexShrink(n),
                              YGNodeStyleGetWidth(n), YGNodeStyleGetHeight(n),
                              YGNodeStyleGetMinWidth(n), YGNodeStyleGetMinHeight(n)};
    const OwnStyle& own = *m_ownStyle;

    const auto* att = qobject_cast<TuiAttached*>(
        qmlAttachedPropertiesObject<TuiAttached>(this, false));
    const TuiLayoutHints hints = att ? att->hints() : TuiLayoutHints();

    // The fill properties mean growing along the direction of the parent, and
    // stretching across it.
    bool inRow = false;
    if (m_parentItem) {
        const YGFlexDirection d =
            YGNodeStyleGetFlexDirection(m_parentItem->yogaContentNode());
        inRow = d == YGFlexDirectionRow || d == YGFlexDirectionRowReverse;
    }
    const bool fillMain  = inRow ? hints.fillWidth : hints.fillHeight;
    const bool fillCross = inRow ? hints.fillHeight : hints.fillWidth;

    // Record which axis is the parent's MAIN axis and filled, so a scroll
    // widget's measure func can defer that axis to flex and share the bounded
    // space with siblings (see tui::scrollMeasureSize).  Cross-axis fill
    // uses alignSelf Stretch and stays measured, so it must not set the flag.
    const bool fillW = inRow && fillMain, fillH = !inRow && fillMain;
    if (fillW != m_scrollFillWidth || fillH != m_scrollFillHeight) {
        m_scrollFillWidth = fillW;
        m_scrollFillHeight = fillH;
        if (YGNodeHasMeasureFunc(n))
            YGNodeMarkDirty(n);
    }

    float grow = fillMain ? 1.0f : own.grow;
    float shrink = fillMain ? 0.0f : own.shrink;
    if (hints.flexGrow >= 0)
        grow = hints.flexGrow;
    if (hints.flexShrink >= 0)
        shrink = hints.flexShrink;

    // AlignAuto (the default) means "inherit the parent's alignItems".
    YGAlign align = static_cast<YGAlign>(hints.alignSelf);
    const bool stretch = fillCross && align == YGAlignAuto;
    if (stretch)
        align = YGAlignStretch;

    // preferredWidth/Height — fixed dimensions when not filling. Only an item
    // without a size of its own can stretch.
    const auto points = [](float v) { return YGValue{v, YGUnitPoint}; };
    // What the constructor of a widget gave is the size of its look.
    const float frame = 2 * (m_padding + (m_border ? 1 : 0));
    const auto framed = [frame](YGValue v) {
        return v.unit == YGUnitPoint ? YGValue{v.value + frame, YGUnitPoint} : v;
    };
    YGValue width = framed(own.width), height = framed(own.height);
    if (stretch && !inRow)
        width = YGValueAuto;
    else if (!hints.fillWidth && hints.preferredWidth > 0)
        width = points(hints.preferredWidth);
    else if (m_explicitWidth)
        width = points(float(m_explicitWidthValue));
    if (stretch && inRow)
        height = YGValueAuto;
    else if (!hints.fillHeight && hints.preferredHeight > 0)
        height = points(hints.preferredHeight);
    else if (m_explicitHeight)
        height = points(float(m_explicitHeightValue));

    if (fillsByDefault() && width.unit != YGUnitPoint && height.unit != YGUnitPoint
        && grow == 0 && hints.alignSelf == TuiAttached::AlignAuto) {
        grow = 1;
        align = YGAlignStretch;
    }

    YGNodeStyleSetFlexGrow(n, grow);
    YGNodeStyleSetFlexShrink(n, shrink);
    YGNodeStyleSetAlignSelf(n, align);
    ::setWidth(n, width);
    ::setHeight(n, height);
    YGNodeStyleSetMinWidth(n, pointsOrNone(hints.minimumWidth, framed(own.minWidth)));
    YGNodeStyleSetMinHeight(n, pointsOrNone(hints.minimumHeight, framed(own.minHeight)));
    YGNodeStyleSetMaxWidth(n, pointsOrNone(hints.maximumWidth));
    YGNodeStyleSetMaxHeight(n, pointsOrNone(hints.maximumHeight));

    // 'margins' is the all-edges shorthand; an edge that was set has its own (same
    // priority as QtQuick.Layouts).
    YGNodeStyleSetMargin(n, YGEdgeAll, hints.margins);
    YGNodeStyleSetMargin(n, YGEdgeLeft, hints.leftMargin.value_or(YGUndefined));
    YGNodeStyleSetMargin(n, YGEdgeTop, hints.topMargin.value_or(YGUndefined));
    YGNodeStyleSetMargin(n, YGEdgeRight, hints.rightMargin.value_or(YGUndefined));
    YGNodeStyleSetMargin(n, YGEdgeBottom, hints.bottomMargin.value_or(YGUndefined));
}
