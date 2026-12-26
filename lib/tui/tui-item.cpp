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

static tui::Style mapToStyle(const QVariantMap& m)
{
    tui::Style s;
    s.fg    = m.value(QStringLiteral("fg")).toInt();
    s.bg    = m.value(QStringLiteral("bg")).toInt();
    s.attrs = m.value(QStringLiteral("attrs")).toInt();
    return s;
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
    // Remove from the m_children it is in before freeing the Yoga node.  Without
    // this, the parent's paintTree() / applyLayoutResults() would dereference a
    // dangling pointer after a dynamic item deletion.  Not through parent(): the
    // two need not be the same item.
    if (m_parentItem)
        m_parentItem->unlinkChild(this);
    // QObject deletes the children after this destructor, when m_children is gone.
    for (TuiItem* child : std::as_const(m_children))
        child->m_parentItem = nullptr;

    // Same reasoning one level up: the screen holds raw m_focusedItem /
    // m_mouseGrabber pointers, so a dynamically destroyed item (a modal torn
    // down on its `done` signal) must clear them.  findScreen() returns null
    // once the screen itself is unwinding — by then there is nothing to clear.
    if (TuiScreenBase* s = findScreen())
        s->itemDestroyed(this);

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
    m_explicitX = true;
    if (m_x == v)
        return;
    m_x = v;
    if (m_complete && m_ygNode) {
        YGNodeStyleSetPositionType(m_ygNode, YGPositionTypeAbsolute);
        YGNodeStyleSetPosition(m_ygNode, YGEdgeLeft, float(v));
        scheduleLayout();
    }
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
    m_explicitY = true;
    if (m_y == v)
        return;
    m_y = v;
    if (m_complete && m_ygNode) {
        YGNodeStyleSetPositionType(m_ygNode, YGPositionTypeAbsolute);
        YGNodeStyleSetPosition(m_ygNode, YGEdgeTop, float(v));
        scheduleLayout();
    }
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
    m_explicitWidth = true;
    m_explicitWidthValue = v;
    if (m_width == v)
        return;
    m_width = v;
    if (m_complete && m_ygNode) {
        YGNodeStyleSetWidth(m_ygNode, float(v));
        scheduleLayout();
    }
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
    m_explicitHeight = true;
    m_explicitHeightValue = v;
    if (m_height == v)
        return;
    m_height = v;
    if (m_complete && m_ygNode) {
        YGNodeStyleSetHeight(m_ygNode, float(v));
        scheduleLayout();
    }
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
        if (!v && m_activeFocus) {
            if (TuiScreenBase* s = findScreen())
                s->focusNext();
        }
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
    if (m_complete && v) {
        if (TuiScreenBase* s = findScreen())
            s->requestFocus(this);
    }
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
    if (m_cursorInfoExplicit) {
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
    if (m_complete && m_ygNode) {
        if (m_border)
            YGNodeStyleSetPadding(m_ygNode, YGEdgeAll, 1.0f);
        else
            YGNodeStyleSetPadding(m_ygNode, YGEdgeAll, 0.0f);
        scheduleLayout();
    }
    emit borderChanged();
    scheduleRender();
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
    // findScreen() only walks ancestors, so handle the case where `this` is
    // itself the Screen/InlineRegion root.
    const TuiScreenBase* scr = qobject_cast<const TuiScreenBase*>(this);
    if (!scr)
        scr = findScreen();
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
    return styleToMap(focusStyle(mapToStyle(baseStyle)));
}

// -----------------------------------------------------------------------------

QVariantMap TuiItem::resolveSecondary(const QString& roleName, const QVariantMap& baseStyle) const
{
    return styleToMap(secondaryStyle(roleFromName(roleName), mapToStyle(baseStyle)));
}

// -----------------------------------------------------------------------------

QVariantMap TuiItem::resolveMuted(const QVariantMap& baseStyle) const
{
    return styleToMap(mutedStyle(mapToStyle(baseStyle)));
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
    emit wheel(ev);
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
    if (m_complete) {
        YGNodeInsertChild(yogaContentNode(), child->m_ygNode, index);
        setupAppearance();
        scheduleLayout();
    }
}

// -----------------------------------------------------------------------------

void TuiItem::unlinkChild(TuiItem* child)
{
    if (!m_children.removeOne(child))
        return;
    child->m_parentItem = nullptr;
    if (YGNodeRef owner = YGNodeGetOwner(child->m_ygNode))
        YGNodeRemoveChild(owner, child->m_ygNode);
    if (m_complete)
        updateMeasureFunc();   // a leaf again
    scheduleLayout();
}

// -----------------------------------------------------------------------------

void TuiItem::prepareForChild()
{
    if (m_settingUpAppearance || m_appearance)
        return;
    if (!skinRoleName().isEmpty())
        engageContainerLayout();
    else if (YGNodeHasMeasureFunc(yogaContentNode()))
        YGNodeSetMeasureFunc(yogaContentNode(), nullptr);
}

// -----------------------------------------------------------------------------

void TuiItem::classBegin() {}

// -----------------------------------------------------------------------------

void TuiItem::componentComplete()
{
    m_complete = true;
    // Model-B: if a skinnable widget will get an appearance delegate, become a
    // Row container BEFORE syncYogaChildren() inserts children into what might
    // still be a measured node (Yoga rejects children on a measured node).
    if (appearanceWanted())
        engageContainerLayout();
    prepareComplete();
    syncYogaChildren();
    // Apply explicit geometry to Yoga node.
    if (m_explicitX || m_explicitY) {
        YGNodeStyleSetPositionType(m_ygNode, YGPositionTypeAbsolute);
        if (m_explicitX)
            YGNodeStyleSetPosition(m_ygNode, YGEdgeLeft, float(m_x));
        if (m_explicitY)
            YGNodeStyleSetPosition(m_ygNode, YGEdgeTop, float(m_y));
    }
    if (m_explicitWidth)
        YGNodeStyleSetWidth(m_ygNode, float(m_explicitWidthValue));
    if (m_explicitHeight)
        YGNodeStyleSetHeight(m_ygNode, float(m_explicitHeightValue));
    // Apply self-size / flex-container styling before the border block below,
    // so a bordered item's 1-cell padding still wins over any flex padding.
    if (m_flexConfigured)
        applyFlexStyle();
    updateMeasureFunc();
    // A declaratively-set border reserves a 1-cell ring for the box drawing.
    // (Layout containers re-apply their own padding after this, so this only
    // takes effect for items without an explicit padding property — e.g. Popup.)
    if (m_border)
        YGNodeStyleSetPadding(m_ygNode, YGEdgeAll, 1.0f);
    applyAttachedProps();
    // Model-B: create the appearance delegate last, after this item's own
    // layout config is in place (so the appearance child / author children lay
    // out correctly).
    setupAppearance();
}

// -----------------------------------------------------------------------------

bool TuiItem::appearanceWanted() const
{
    const QString role = skinRoleName();
    return !role.isEmpty() && (resolveSkin(role) || authorChildCount() > 0);
}

// -----------------------------------------------------------------------------

void TuiItem::engageContainerLayout()
{
    // A measured Yoga node cannot have children; drop the measure func and flow
    // the appearance child (and any author children) horizontally.  Clearing a
    // node that has no measure func is a harmless no-op (e.g. Input).
    YGNodeSetMeasureFunc(yogaNode(), nullptr);
    YGNodeStyleSetFlexDirection(yogaNode(), YGFlexDirectionRow);
}

// -----------------------------------------------------------------------------

TuiItem* TuiItem::instantiateSkinAppearance(const QString& name)
{
    QQmlComponent* comp = resolveSkin(name);
    if (!comp)
        return nullptr;
    // The skin's QML reads the widget's live state as `host`.
    auto* ctx = new QQmlContext(tui::contextFor(comp, this));
    auto* host = new TuiSkinHost(this);
    ctx->setContextObject(host);
    QObject* obj = comp->beginCreate(ctx);
    if (obj) {
        ctx->setParent(obj);
        host->setParent(obj);
    }
    auto* app = qobject_cast<TuiItem*>(obj);
    if (app) {
        app->setParent(this);
        insertChild(0, app);
        comp->completeCreate();
        QQmlEngine::setObjectOwnership(obj, QQmlEngine::CppOwnership);
    } else if (obj) {
        delete obj;
    } else {
        delete ctx;
        delete host;
    }
    return app;
}

// -----------------------------------------------------------------------------

void TuiItem::setupAppearance()
{
    if (m_appearance || m_settingUpAppearance)
        return;
    const QString role = skinRoleName();
    if (role.isEmpty())
        return;

    const QScopedValueRollback guard(m_settingUpAppearance, true);
    TuiItem* app = instantiateSkinAppearance(role);
    if (!app && authorChildCount() > 0) {
        // No skin, but author children: the C++ default look becomes an
        // internal leaf so author children flow beside the chrome.
        app = createDefaultAppearance();
        if (app) {
            insertChild(0, app);
            m_cppApp = app;
        }
    }
    if (!app)
        return;

    m_appearance = app;
    app->setInternal(true);
    app->setMouseEnabled(QVariant(QStringLiteral("off")));  // clicks fall through
    markAppearanceDirty();
}

// -----------------------------------------------------------------------------

void TuiItem::markAppearanceDirty()
{
    // Only a leaf with a custom measure func may mark itself dirty (Yoga
    // asserts otherwise); a flexGrow appearance (Input) self-sizes from layout.
    if (m_cppApp && YGNodeHasMeasureFunc(m_cppApp->yogaNode()))
        YGNodeMarkDirty(m_cppApp->yogaNode());
    scheduleLayout();
}

// -----------------------------------------------------------------------------

TuiPainter* TuiItem::beginPaint(tui::CellBuffer& buf)
{
    m_painter.retarget(&buf, x(), y(), width(), height());
    return &m_painter;
}

// -----------------------------------------------------------------------------

void TuiItem::paint(tui::CellBuffer& buf, tui::ColorTier)
{
    if (!isVisible() || width() <= 0 || height() <= 0)
        return;
    emit paintRequested(beginPaint(buf));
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
    const QObject* p = parent();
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

void TuiItem::applyLayoutResults()
{
    // Yoga gives positions relative to the parent node. Convert to absolute
    // by adding the parent's already-computed absolute position.
    int parentAbsX = 0, parentAbsY = 0;
    if (auto* pi = qobject_cast<TuiItem*>(parent())) {
        parentAbsX = pi->m_x;
        parentAbsY = pi->m_y;
    }
    m_x = parentAbsX + int(YGNodeLayoutGetLeft(m_ygNode));
    m_y = parentAbsY + int(YGNodeLayoutGetTop(m_ygNode));
    m_width = int(YGNodeLayoutGetWidth(m_ygNode));
    m_height = int(YGNodeLayoutGetHeight(m_ygNode));
    for (auto* child : m_children)
        child->applyLayoutResults();
}

// -----------------------------------------------------------------------------

void TuiItem::applyAttachedProps()
{
    if (!m_ygNode)
        return;

    // Read attached properties (if any were set on this item).
    TuiAttached* att = qobject_cast<TuiAttached*>(
        qmlAttachedPropertiesObject<TuiAttached>(this, false));
    if (!att) {
        // No attached props — apply explicit geometry if set.
        if (m_explicitWidth)
            YGNodeStyleSetWidth(m_ygNode, float(m_explicitWidthValue));
        if (m_explicitHeight)
            YGNodeStyleSetHeight(m_ygNode, float(m_explicitHeightValue));
        if (m_scrollFillWidth || m_scrollFillHeight) {
            m_scrollFillWidth = m_scrollFillHeight = false;
            if (YGNodeHasMeasureFunc(m_ygNode))
                YGNodeMarkDirty(m_ygNode);
        }
        return;
    }

    // Determine parent's flex direction for axis-aware fill mapping.
    bool isRowParent = false;
    if (auto* pi = qobject_cast<TuiItem*>(parent())) {
        if (pi->yogaNode())
            isRowParent = (YGNodeStyleGetFlexDirection(pi->yogaNode()) == YGFlexDirectionRow);
    }

    // fillWidth / fillHeight — axis-aware.
    if (att->fillWidth()) {
        if (isRowParent) {
            if (att->flexGrow() < 0)
                YGNodeStyleSetFlexGrow(m_ygNode, 1.0f);
            if (att->flexShrink() < 0)
                YGNodeStyleSetFlexShrink(m_ygNode, 0.0f);
        } else {
            YGNodeStyleSetAlignSelf(m_ygNode, YGAlignStretch);
        }
    }
    if (att->fillHeight()) {
        if (!isRowParent) {
            if (att->flexGrow() < 0)
                YGNodeStyleSetFlexGrow(m_ygNode, 1.0f);
            if (att->flexShrink() < 0)
                YGNodeStyleSetFlexShrink(m_ygNode, 0.0f);
        } else {
            YGNodeStyleSetAlignSelf(m_ygNode, YGAlignStretch);
        }
    }

    // Record which axis is the parent's MAIN axis and filled, so a scroll
    // widget's measure func can defer that axis to flex and share the bounded
    // space with siblings (see tui::scrollMeasureSize).  Cross-axis fill above
    // uses alignSelf Stretch and stays measured, so it must not set the flag.
    bool fillW = isRowParent && att->fillWidth();
    bool fillH = !isRowParent && att->fillHeight();
    if (fillW != m_scrollFillWidth || fillH != m_scrollFillHeight) {
        m_scrollFillWidth = fillW;
        m_scrollFillHeight = fillH;
        if (YGNodeHasMeasureFunc(m_ygNode))
            YGNodeMarkDirty(m_ygNode);
    }

    // Explicit flexGrow / flexShrink override fill defaults.
    if (att->flexGrow() >= 0)
        YGNodeStyleSetFlexGrow(m_ygNode, att->flexGrow());
    if (att->flexShrink() >= 0)
        YGNodeStyleSetFlexShrink(m_ygNode, att->flexShrink());

    // preferredWidth/Height — set as fixed dimensions when not filling.
    if (!att->fillWidth() && att->preferredWidth() > 0)
        YGNodeStyleSetWidth(m_ygNode, att->preferredWidth());
    else if (!att->fillWidth() && m_explicitWidth)
        YGNodeStyleSetWidth(m_ygNode, float(m_explicitWidthValue));

    if (!att->fillHeight() && att->preferredHeight() > 0)
        YGNodeStyleSetHeight(m_ygNode, att->preferredHeight());
    else if (!att->fillHeight() && m_explicitHeight)
        YGNodeStyleSetHeight(m_ygNode, float(m_explicitHeightValue));

    // min/max constraints.
    // Always apply so that a binding can clear a previously-set value.
    // minimumWidth/Height 0 = no lower bound (Yoga already defaults to this).
    // maximumWidth/Height 0 = remove the upper-bound constraint (use YGUndefined).
    YGNodeStyleSetMinWidth(m_ygNode, att->minimumWidth());
    YGNodeStyleSetMinHeight(m_ygNode, att->minimumHeight());
    YGNodeStyleSetMaxWidth(m_ygNode,
        att->maximumWidth()  > 0 ? att->maximumWidth()  : YGUndefined);
    YGNodeStyleSetMaxHeight(m_ygNode,
        att->maximumHeight() > 0 ? att->maximumHeight() : YGUndefined);

    // alignSelf override.  AlignAuto (the default) means "inherit the parent's
    // alignItems", so applying it unconditionally is behaviour-neutral.
    YGNodeStyleSetAlignSelf(m_ygNode, static_cast<YGAlign>(att->alignSelf()));

    // Margins — 'margins' is the all-edges shorthand; per-edge values
    // override individual sides (same priority as QtQuick.Layouts).
    // Apply the shorthand unconditionally so a binding that resets it to 0
    // actually clears the Yoga margin.  Per-edge overrides are only applied
    // when > 0 to avoid zeroing an edge that should inherit from 'margins';
    // a future explicit-set tracking flag can lift that limitation.
    YGNodeStyleSetMargin(m_ygNode, YGEdgeAll, att->margins());
    if (att->leftMargin()   > 0)
        YGNodeStyleSetMargin(m_ygNode, YGEdgeLeft,   att->leftMargin());
    if (att->topMargin()    > 0)
        YGNodeStyleSetMargin(m_ygNode, YGEdgeTop,    att->topMargin());
    if (att->rightMargin()  > 0)
        YGNodeStyleSetMargin(m_ygNode, YGEdgeRight,  att->rightMargin());
    if (att->bottomMargin() > 0)
        YGNodeStyleSetMargin(m_ygNode, YGEdgeBottom, att->bottomMargin());
}
