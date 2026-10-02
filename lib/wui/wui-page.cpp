#include "wui-page.h"
#include "wui-sync.h"

#include <QTimer>

WuiPage::WuiPage(QObject* parent) : WuiElement(parent)
{
    setProperty("tag", QStringLiteral("page"));
}

WuiPage::~WuiPage()
{
    delete m_sync;    // before the tree it watches goes
    m_sync = nullptr;
}

void WuiPage::setChannel(QObject* ch)
{
    if (m_channel == ch)
        return;
    if (m_sync) {           // a new channel is a new connection: start over
        delete m_sync;
        m_sync = nullptr;
    }
    m_channel = ch;
    emit channelChanged();
    maybeStart();
}

void WuiPage::componentComplete()
{
    WuiElement::componentComplete();
    maybeStart();
}

void WuiPage::maybeStart()
{
    if (!isComplete() || !m_channel || m_sync)
        return;
    m_sync = new WuiSync(this, m_channel);
    connect(m_sync, &WuiSync::closed, this, &WuiPage::closed);
    // The first dump waits one loop turn: componentComplete runs while the
    // creator is still finishing the tree (children complete in their own
    // order, bindings are still settling), and the host's load() has not
    // returned yet.
    QPointer<WuiSync> sync = m_sync;
    QTimer::singleShot(0, this, [sync] { if (sync) sync->start(); });
}

void WuiPage::deliverFocus(WuiElement* el)
{
    if (m_sync)
        m_sync->deliverFocus(el);
}
