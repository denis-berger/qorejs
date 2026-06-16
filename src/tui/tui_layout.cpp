#include "tui_layout.h"

// -----------------------------------------------------------------------------
// TuiHbox

TuiHbox::TuiHbox(QObject* parent)
    : TuiItem(parent)
{
    YGNodeStyleSetFlexDirection(yogaNode(), YGFlexDirectionRow);
    YGNodeStyleSetAlignItems(yogaNode(), YGAlignStretch);
}

// -----------------------------------------------------------------------------

float TuiHbox::spacing() const
{
    return m_spacing;
}

// -----------------------------------------------------------------------------

void TuiHbox::setSpacing(float v)
{
    if (qFuzzyCompare(1.0f + m_spacing, 1.0f + v))
        return;
    m_spacing = v;
    YGNodeStyleSetGap(yogaNode(), YGGutterAll, v);
    scheduleLayout();
    emit spacingChanged();
}

// -----------------------------------------------------------------------------

TuiAttached::Justify TuiHbox::justifyContent() const
{
    return m_justifyContent;
}

// -----------------------------------------------------------------------------

void TuiHbox::setJustifyContent(TuiAttached::Justify v)
{
    if (m_justifyContent == v)
        return;
    m_justifyContent = v;
    YGNodeStyleSetJustifyContent(yogaNode(), static_cast<YGJustify>(v));
    scheduleLayout();
    emit justifyContentChanged();
}

// -----------------------------------------------------------------------------

TuiAttached::Align TuiHbox::alignItems() const
{
    return m_alignItems;
}

// -----------------------------------------------------------------------------

void TuiHbox::setAlignItems(TuiAttached::Align v)
{
    if (m_alignItems == v)
        return;
    m_alignItems = v;
    YGNodeStyleSetAlignItems(yogaNode(), static_cast<YGAlign>(v));
    scheduleLayout();
    emit alignItemsChanged();
}

// -----------------------------------------------------------------------------

float TuiHbox::padding() const
{
    return m_padding;
}

// -----------------------------------------------------------------------------

void TuiHbox::setPadding(float v)
{
    if (qFuzzyCompare(1.0f + m_padding, 1.0f + v))
        return;
    m_padding = v;
    YGNodeStyleSetPadding(yogaNode(), YGEdgeAll, v);
    scheduleLayout();
    emit paddingChanged();
}

// -----------------------------------------------------------------------------

void TuiHbox::componentComplete()
{
    TuiItem::componentComplete();
    YGNodeStyleSetGap(yogaNode(), YGGutterAll, m_spacing);
    YGNodeStyleSetJustifyContent(yogaNode(), static_cast<YGJustify>(m_justifyContent));
    YGNodeStyleSetAlignItems(yogaNode(), static_cast<YGAlign>(m_alignItems));
    if (m_padding > 0)
        YGNodeStyleSetPadding(yogaNode(), YGEdgeAll, m_padding);
}

// -----------------------------------------------------------------------------
// TuiGrid

TuiGrid::TuiGrid(QObject* parent)
    : TuiItem(parent)
{
    YGNodeStyleSetFlexDirection(yogaNode(), YGFlexDirectionRow);
    YGNodeStyleSetFlexWrap(yogaNode(), YGWrapWrap);
    YGNodeStyleSetAlignItems(yogaNode(), YGAlignStretch);
}

// -----------------------------------------------------------------------------

int TuiGrid::columns() const
{
    return m_columns;
}

// -----------------------------------------------------------------------------

void TuiGrid::setColumns(int v)
{
    if (v < 1)
        v = 1;
    if (m_columns == v)
        return;
    m_columns = v;
    applyChildBasis();
    emit columnsChanged();
    scheduleLayout();
}

// -----------------------------------------------------------------------------

float TuiGrid::spacing() const
{
    return m_spacing;
}

// -----------------------------------------------------------------------------

void TuiGrid::setSpacing(float v)
{
    if (qFuzzyCompare(1.0f + m_spacing, 1.0f + v))
        return;
    m_spacing = v;
    YGNodeStyleSetGap(yogaNode(), YGGutterAll, v);
    scheduleLayout();
    emit spacingChanged();
}

// -----------------------------------------------------------------------------

float TuiGrid::padding() const
{
    return m_padding;
}

// -----------------------------------------------------------------------------

void TuiGrid::setPadding(float v)
{
    if (qFuzzyCompare(1.0f + m_padding, 1.0f + v))
        return;
    m_padding = v;
    YGNodeStyleSetPadding(yogaNode(), YGEdgeAll, v);
    scheduleLayout();
    emit paddingChanged();
}

// -----------------------------------------------------------------------------

void TuiGrid::componentComplete()
{
    TuiItem::componentComplete();
    YGNodeStyleSetGap(yogaNode(), YGGutterAll, m_spacing);
    if (m_padding > 0)
        YGNodeStyleSetPadding(yogaNode(), YGEdgeAll, m_padding);
    applyChildBasis();
}

// -----------------------------------------------------------------------------

void TuiGrid::insertChild(int index, TuiItem* child)
{
    TuiItem::insertChild(index, child);
    applyBasisToChild(child);
}

// -----------------------------------------------------------------------------

void TuiGrid::applyChildBasis()
{
    for (int i = 0; i < childCount(); ++i)
        applyBasisToChild(childAt(i));
}

// -----------------------------------------------------------------------------

void TuiGrid::applyBasisToChild(TuiItem* child)
{
    float pct = 100.0f / float(m_columns);
    YGNodeStyleSetFlexBasisPercent(child->yogaNode(), pct);
    YGNodeStyleSetFlexGrow(child->yogaNode(), 0);
    YGNodeStyleSetFlexShrink(child->yogaNode(), 0);
}

// -----------------------------------------------------------------------------
// TuiVbox

TuiVbox::TuiVbox(QObject* parent)
    : TuiItem(parent)
{
    YGNodeStyleSetFlexDirection(yogaNode(), YGFlexDirectionColumn);
    YGNodeStyleSetAlignItems(yogaNode(), YGAlignStretch);
}

// -----------------------------------------------------------------------------

float TuiVbox::spacing() const
{
    return m_spacing;
}

// -----------------------------------------------------------------------------

void TuiVbox::setSpacing(float v)
{
    if (qFuzzyCompare(1.0f + m_spacing, 1.0f + v))
        return;
    m_spacing = v;
    YGNodeStyleSetGap(yogaNode(), YGGutterAll, v);
    scheduleLayout();
    emit spacingChanged();
}

// -----------------------------------------------------------------------------

TuiAttached::Justify TuiVbox::justifyContent() const
{
    return m_justifyContent;
}

// -----------------------------------------------------------------------------

void TuiVbox::setJustifyContent(TuiAttached::Justify v)
{
    if (m_justifyContent == v)
        return;
    m_justifyContent = v;
    YGNodeStyleSetJustifyContent(yogaNode(), static_cast<YGJustify>(v));
    scheduleLayout();
    emit justifyContentChanged();
}

// -----------------------------------------------------------------------------

TuiAttached::Align TuiVbox::alignItems() const
{
    return m_alignItems;
}

// -----------------------------------------------------------------------------

void TuiVbox::setAlignItems(TuiAttached::Align v)
{
    if (m_alignItems == v)
        return;
    m_alignItems = v;
    YGNodeStyleSetAlignItems(yogaNode(), static_cast<YGAlign>(v));
    scheduleLayout();
    emit alignItemsChanged();
}

// -----------------------------------------------------------------------------

float TuiVbox::padding() const
{
    return m_padding;
}

// -----------------------------------------------------------------------------

void TuiVbox::setPadding(float v)
{
    if (qFuzzyCompare(1.0f + m_padding, 1.0f + v))
        return;
    m_padding = v;
    YGNodeStyleSetPadding(yogaNode(), YGEdgeAll, v);
    scheduleLayout();
    emit paddingChanged();
}

// -----------------------------------------------------------------------------

void TuiVbox::componentComplete()
{
    TuiItem::componentComplete();
    YGNodeStyleSetGap(yogaNode(), YGGutterAll, m_spacing);
    YGNodeStyleSetJustifyContent(yogaNode(), static_cast<YGJustify>(m_justifyContent));
    YGNodeStyleSetAlignItems(yogaNode(), static_cast<YGAlign>(m_alignItems));
    if (m_padding > 0)
        YGNodeStyleSetPadding(yogaNode(), YGEdgeAll, m_padding);
}

// -----------------------------------------------------------------------------
// TuiStack

TuiStack::TuiStack(QObject* parent)
    : TuiItem(parent)
{
    YGNodeStyleSetFlexDirection(yogaNode(), YGFlexDirectionColumn);
    YGNodeStyleSetAlignItems(yogaNode(), YGAlignStretch);
}

// -----------------------------------------------------------------------------

int TuiStack::currentIndex() const
{
    return m_currentIndex;
}

// -----------------------------------------------------------------------------

void TuiStack::setCurrentIndex(int v)
{
    if (v < 0)
        v = 0;
    if (v >= childCount())
        v = childCount() - 1;
    if (m_currentIndex == v)
        return;
    m_currentIndex = v;
    applyDisplayStates();
    emit currentIndexChanged();
}

// -----------------------------------------------------------------------------

int TuiStack::count() const
{
    return childCount();
}

// -----------------------------------------------------------------------------

void TuiStack::componentComplete()
{
    TuiItem::componentComplete();
    applyDisplayStates();
}

// -----------------------------------------------------------------------------

void TuiStack::insertChild(int index, TuiItem* child)
{
    TuiItem::insertChild(index, child);
    if (index == m_currentIndex)
        child->setVisible(true);
    else
        child->setVisible(false);
    emit countChanged();
}

// -----------------------------------------------------------------------------

void TuiStack::applyDisplayStates()
{
    for (int i = 0; i < childCount(); ++i) {
        TuiItem* child = childAt(i);
        child->setVisible(i == m_currentIndex);
    }
    scheduleLayout();
}
