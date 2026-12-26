#include "tui-layout.h"

#include "tui-repeater.h"
#include "tui-screen-base.h"

// -----------------------------------------------------------------------------
// TuiHbox, TuiVbox

TuiHbox::TuiHbox(QObject* parent)
    : TuiItem(parent)
{
    presetFlex(TuiAttached::Row);
}

// -----------------------------------------------------------------------------

TuiVbox::TuiVbox(QObject* parent)
    : TuiItem(parent)
{
    presetFlex(TuiAttached::Column);
}

// -----------------------------------------------------------------------------
// TuiGrid

TuiGrid::TuiGrid(QObject* parent)
    : TuiItem(parent)
{
    presetFlex(TuiAttached::Row, TuiAttached::Wrap);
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
    updateBasis();
    emit columnsChanged();
    scheduleLayout();
}

// -----------------------------------------------------------------------------

void TuiGrid::childInserted(TuiItem* child)
{
    if (!child->isOverlay())
        YGNodeStyleSetFlexBasisPercent(child->yogaNode(), m_basis);
}

// -----------------------------------------------------------------------------

void TuiGrid::childRemoved(TuiItem* child)
{
    YGNodeStyleSetFlexBasisAuto(child->yogaNode());
}

// -----------------------------------------------------------------------------

void TuiGrid::updateBasis()
{
    // The gaps come out of the inner width, and Yoga knows no "percent minus
    // cells": they are converted with the width of the last layout.
    const auto edges = [this](auto get) {
        return get(yogaNode(), YGEdgeLeft) + get(yogaNode(), YGEdgeRight);
    };
    const float inner = YGNodeLayoutGetWidth(yogaNode())
        - edges(YGNodeLayoutGetPadding) - edges(YGNodeLayoutGetBorder);
    const float gaps = spacing() * float(m_columns - 1);
    float basis = 100.0f / float(m_columns);
    if (gaps > 0 && inner > gaps)
        // Slightly less, or a rounding error puts the last column in the next row.
        basis *= (inner - gaps) / inner * 0.99999f;
    if (qFuzzyCompare(basis, m_basis))
        return;
    m_basis = basis;
    for (int i = 0; i < childCount(); ++i)
        childInserted(childAt(i));
    if (TuiScreenBase* s = findScreen())
        s->layoutAgain();
}

// -----------------------------------------------------------------------------

void TuiGrid::applyLayoutResults()
{
    TuiItem::applyLayoutResults();
    if (isVisible())
        updateBasis();
}

// -----------------------------------------------------------------------------
// TuiStack

TuiStack::TuiStack(QObject* parent)
    : TuiItem(parent)
{
    presetFlex(TuiAttached::Column);
}

// -----------------------------------------------------------------------------

QVector<TuiItem*> TuiStack::pages() const
{
    QVector<TuiItem*> pages;
    for (int i = 0; i < childCount(); ++i) {
        TuiItem* child = childAt(i);
        if (!child->isOverlay() && !qobject_cast<TuiRepeater*>(child))
            pages.append(child);
    }
    return pages;
}

// -----------------------------------------------------------------------------

int TuiStack::currentIndex() const
{
    return m_currentIndex;
}

// -----------------------------------------------------------------------------

void TuiStack::setCurrentIndex(int v)
{
    // Without pages there is nothing to clamp to: during construction, and with a
    // Repeater that has no model yet.
    if (isComplete() && count() > 0)
        v = qMin(v, count() - 1);
    v = qMax(v, 0);
    if (m_currentIndex == v)
        return;
    m_currentIndex = v;
    if (isComplete())
        applyDisplayStates();
    emit currentIndexChanged();
}

// -----------------------------------------------------------------------------

int TuiStack::count() const
{
    return pages().size();
}

// -----------------------------------------------------------------------------

void TuiStack::componentComplete()
{
    TuiItem::componentComplete();
    applyDisplayStates();
    updateCount();
}

// -----------------------------------------------------------------------------

void TuiStack::childInserted(TuiItem*)
{
    if (!isComplete())
        return;
    applyDisplayStates();
    updateCount();
}

// -----------------------------------------------------------------------------

void TuiStack::childRemoved(TuiItem*)
{
    // Not now: a Repeater takes all of its pages out before it makes new ones.
    m_pagesChanged = true;
    updateCount();
}

// -----------------------------------------------------------------------------

void TuiStack::updateCount()
{
    const int n = count();
    if (m_count == n)
        return;
    m_count = n;
    emit countChanged();
}

// -----------------------------------------------------------------------------

void TuiStack::applyAttachedProps()
{
    // Runs before every layout.
    if (isComplete()) {
        if (m_currentIndex >= count() && count() > 0)
            setCurrentIndex(count() - 1);
        if (m_pagesChanged)
            applyDisplayStates();
    }
    TuiItem::applyAttachedProps();
}

// -----------------------------------------------------------------------------

void TuiStack::applyDisplayStates()
{
    m_pagesChanged = false;
    const QVector<TuiItem*> all = pages();
    for (int i = 0; i < all.size(); ++i)
        all.at(i)->setVisible(i == m_currentIndex);
    scheduleLayout();
}
