#include "tui-popup.h"

#include "tui-screen-base.h"

#include <yoga/Yoga.h>

#include <QtGlobal>

// -----------------------------------------------------------------------------

TuiPopup::TuiPopup(QObject* parent)
    : TuiItem(parent)
{
    // Not in the layout of its parent: its place comes from applyLayoutResults().
    YGNodeStyleSetPositionType(yogaNode(), YGPositionTypeAbsolute);
    YGNodeStyleSetFlexDirection(yogaNode(), YGFlexDirectionColumn);
}

// -----------------------------------------------------------------------------

void TuiPopup::componentComplete()
{
    TuiItem::componentComplete();
    // An x or y may have changed that.
    YGNodeStyleSetPositionType(yogaNode(), YGPositionTypeAbsolute);
    m_ready = true;
    setVisible(m_open);
    if (m_open)
        // The screen is complete only after its children.
        QMetaObject::invokeMethod(this, &TuiPopup::doOpen, Qt::QueuedConnection);
}

// -----------------------------------------------------------------------------

void TuiPopup::setOpen(bool v)
{
    if (m_open == v)
        return;
    m_open = v;
    emit openChanged();
    // A handler may have changed it back, and then done all this.
    if (m_open != v || !m_ready)
        return;  // componentComplete will apply the initial state
    if (v)
        doOpen();
    else
        doClose();
}

// -----------------------------------------------------------------------------

void TuiPopup::doOpen()
{
    if (!m_open)
        return;  // closed again before the deferred open ran
    TuiScreenBase* s = findScreen();
    if (s && !s->overlaysSupported()) {
        qWarning("Tui.Popup: overlays require a fullscreen Screen "
                 "(not supported inside an InlineRegion)");
        m_open = false;
        emit openChanged();
        setVisible(false);
        return;
    }
    setVisible(true);
    // Without a screen, or in a container that is hidden: the screen finds it when
    // that changes (syncOverlays).
    if (s)
        s->addOverlay(this);
    emit opened();
    scheduleRender();
}

// -----------------------------------------------------------------------------

void TuiPopup::doClose()
{
    setVisible(false);
    if (TuiScreenBase* s = findScreen())
        s->removeOverlay(this);
    emit closed();
    scheduleRender();
}

// -----------------------------------------------------------------------------

void TuiPopup::applyLayoutResults()
{
    TuiItem::applyLayoutResults();
    TuiScreenBase* s = findScreen();
    if (!m_open || !isVisible() || !s)
        return;
    int cx = (s->columns() - width()) / 2;
    int cy = (s->rows() - height()) / 2;
    if (cx < 0)
        cx = 0;
    if (cy < 0)
        cy = 0;
    int dx = cx - x();
    int dy = cy - y();
    if (dx || dy)
        translateSubtree(dx, dy);
}

// -----------------------------------------------------------------------------

void TuiPopup::setModal(bool v)
{
    if (m_modal == v)
        return;
    m_modal = v;
    emit modalChanged();
}

// -----------------------------------------------------------------------------

void TuiPopup::setCloseOnEscape(bool v)
{
    if (m_closeOnEscape == v)
        return;
    m_closeOnEscape = v;
    emit closeOnEscapeChanged();
}

// -----------------------------------------------------------------------------

void TuiPopup::setCloseOnClickOutside(bool v)
{
    if (m_closeOnClickOutside == v)
        return;
    m_closeOnClickOutside = v;
    emit closeOnClickOutsideChanged();
}

// -----------------------------------------------------------------------------

void TuiPopup::setDim(bool v)
{
    if (m_dim == v)
        return;
    m_dim = v;
    emit dimChanged();
    scheduleRender();
}
