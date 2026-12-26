#include "radio.h"

#include "tui/input/key.h"
#include "tui/render/unicode-width.h"

#include <utility>

// -----------------------------------------------------------------------------

// 4-cell indicator: "(•) " / "( ) " (unicode) or "(*) " / "( ) " (ASCII).
static QString radioIndicator(bool checked, bool uni)
{
    QString g = checked ? (uni ? QStringLiteral("(•)") : QStringLiteral("(*)"))
                        : QStringLiteral("( )");
    return g + QLatin1Char(' ');
}

// -----------------------------------------------------------------------------

TuiRadioButton::TuiRadioButton(QObject* parent)
    : TuiItem(parent)
{
    useLookMeasure();
    connect(this, &TuiItem::activeFocusChanged, this, &TuiRadioButton::highlightedChanged);
}

// -----------------------------------------------------------------------------

QString TuiRadioButton::text() const
{
    return m_text;
}

// -----------------------------------------------------------------------------

void TuiRadioButton::setText(const QString& v)
{
    if (m_text == v)
        return;
    m_text = v;
    lookChanged();
    emit textChanged();
    if (TuiRadioSet* s = set())
        s->publish();
}

// -----------------------------------------------------------------------------

bool TuiRadioButton::checked() const
{
    return m_checked;
}

// -----------------------------------------------------------------------------

void TuiRadioButton::setChecked(bool v)
{
    if (m_checked == v)
        return;
    m_checked = v;
    scheduleRender();
    emit checkedChanged();
    emit highlightedChanged();   // highlight follows the checked button in a set
    if (TuiRadioSet* s = set())
        s->buttonChanged(this);
}

// -----------------------------------------------------------------------------

TuiRadioSet* TuiRadioButton::set() const
{
    return qobject_cast<TuiRadioSet*>(m_parentItem);
}

// -----------------------------------------------------------------------------

// In a set, the checked button is "current"; it highlights while the set holds
// active focus. Standalone (no set), fall back to the button's own focus.
bool TuiRadioButton::highlighted() const
{
    const TuiRadioSet* s = set();
    return s ? (s->hasActiveFocus() && m_checked) : hasActiveFocus();
}

// -----------------------------------------------------------------------------

int TuiRadioButton::fg() const
{
    return m_fg;
}

// -----------------------------------------------------------------------------

void TuiRadioButton::setFg(int v)
{
    if (m_fg == v)
        return;
    m_fg = v;
    emit fgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiRadioButton::bg() const
{
    return m_bg;
}

// -----------------------------------------------------------------------------

void TuiRadioButton::setBg(int v)
{
    if (m_bg == v)
        return;
    m_bg = v;
    emit bgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

YGSize TuiRadioButton::measureLook(const tui::MeasureConstraint&)
{
    return {float(4 + tui::textWidth(m_text)), 1.0f};   // "(•) "
}

// -----------------------------------------------------------------------------

void TuiRadioButton::drawLook(TuiPainter* p)
{
    tui::Style s = themed(tui::Role::Base, m_fg, m_bg);
    if (highlighted())
        s = focusStyle(s);
    p->text(0, 0, radioIndicator(m_checked, unicodeGlyphs()) + m_text, s.fg, s.bg, s.attrs);
}

// -----------------------------------------------------------------------------

bool TuiRadioButton::keyEvent(const tui::KeyEvent& e)
{
    const int key = e.key;
    if (key == tui::Enter || key == 0x20) {
        activate();
        return true;
    }
    return TuiItem::keyEvent(e);
}

// -----------------------------------------------------------------------------

void TuiRadioButton::mousePressEvent(TuiMouseEvent* ev)
{
    if (!isLeftPress(ev))
        return;
    ev->setAccepted(true);
    activate();
}

// -----------------------------------------------------------------------------

void TuiRadioButton::activate()
{
    const bool was = m_checked;
    if (TuiRadioSet* s = set())
        s->select(this, /*byUser=*/true);
    else
        setChecked(true);
    if (!was)
        emit toggled();
    emit selected();
}

// -----------------------------------------------------------------------------
// TuiRadioSet

TuiRadioSet::TuiRadioSet(QObject* parent)
    : TuiItem(parent)
{
    presetFlex(TuiAttached::Column, TuiAttached::NoWrap, TuiAttached::AlignFlexStart);
    // The set has the focus, the checked button shows it.
    connect(this, &TuiItem::activeFocusChanged, this, [this]() {
        const QVector<TuiRadioButton*> buttons = radios();
        for (TuiRadioButton* rb : buttons)
            emit rb->highlightedChanged();
    });
}

// -----------------------------------------------------------------------------

int TuiRadioSet::currentIndex() const
{
    return m_current ? int(radios().indexOf(m_current)) : -1;
}

// -----------------------------------------------------------------------------

void TuiRadioSet::setCurrentIndex(int v)
{
    const QVector<TuiRadioButton*> buttons = radios();
    if (v < 0)
        return;
    if (v < buttons.size())
        select(buttons.at(v));
    else if (buttons.isEmpty() || !isComplete())
        m_wantedIndex = v;      // they are still to come
}

// -----------------------------------------------------------------------------

QString TuiRadioSet::currentValue() const
{
    return m_current ? m_current->text() : QString();
}

// -----------------------------------------------------------------------------

void TuiRadioSet::componentComplete()
{
    TuiItem::componentComplete();
    settle();
}

// -----------------------------------------------------------------------------

void TuiRadioSet::childInserted(TuiItem*)
{
    settleSoon();
}

// -----------------------------------------------------------------------------

void TuiRadioSet::childRemoved(TuiItem* child)
{
    // It may be on its way out: only its address counts.
    if (m_current && static_cast<TuiItem*>(m_current.data()) == child) {
        m_current = nullptr;
        m_wantedIndex = qMax(0, m_shownIndex);
    }
    settleSoon();
}

// -----------------------------------------------------------------------------

void TuiRadioSet::settleSoon()
{
    if (!isComplete() || std::exchange(m_settleSoon, true))
        return;
    QMetaObject::invokeMethod(this, &TuiRadioSet::settle, Qt::QueuedConnection);
}

// -----------------------------------------------------------------------------

void TuiRadioSet::settle()
{
    m_settleSoon = false;
    const QVector<TuiRadioButton*> buttons = radios();
    // One that came in checked, or the one that was, or the one at the place of that.
    TuiRadioButton* next = nullptr;
    for (TuiRadioButton* rb : buttons) {
        if (rb->checked() && rb != m_current) {
            next = rb;
            break;
        }
    }
    if (!next)
        next = m_current;
    if (!next && m_wantedIndex >= 0)
        next = buttons.value(qMin(m_wantedIndex, int(buttons.size()) - 1));
    if (next)
        select(next);
    else
        publish();
}

// -----------------------------------------------------------------------------

QVector<TuiRadioButton*> TuiRadioSet::radios() const
{
    QVector<TuiRadioButton*> out;
    for (int i = 0; i < childCount(); ++i) {
        if (auto* rb = qobject_cast<TuiRadioButton*>(childAt(i)))
            out.append(rb);
    }
    return out;
}

// -----------------------------------------------------------------------------

void TuiRadioSet::select(TuiRadioButton* rb, bool byUser)
{
    if (m_inUpdate)
        return;
    const bool other = m_current != rb;
    const QPointer<TuiRadioSet> guard(this);
    m_current = rb;
    m_wantedIndex = -1;
    m_inUpdate = true;
    const QVector<TuiRadioButton*> buttons = radios();
    for (TuiRadioButton* button : buttons)
        button->setChecked(button == rb);
    m_inUpdate = false;
    publish();
    if (guard && byUser && other)
        emit changed();
}

// -----------------------------------------------------------------------------

void TuiRadioSet::buttonChanged(TuiRadioButton* rb)
{
    if (m_inUpdate || !isComplete())
        return;
    if (rb->checked()) {
        select(rb);
    } else if (rb == m_current) {
        m_current = nullptr;
        m_wantedIndex = -1;
        publish();
    }
}

// -----------------------------------------------------------------------------

void TuiRadioSet::publish()
{
    const int index = currentIndex();
    const QString value = currentValue();
    const bool newIndex = std::exchange(m_shownIndex, index) != index;
    const bool newValue = std::exchange(m_shownValue, value) != value;
    const QPointer<TuiRadioSet> guard(this);
    if (newIndex)
        emit currentIndexChanged();
    if (guard && newValue)
        emit currentValueChanged();
}

// -----------------------------------------------------------------------------

bool TuiRadioSet::keyEvent(const tui::KeyEvent& e)
{
    const QVector<TuiRadioButton*> buttons = radios();
    if (buttons.isEmpty())
        return TuiItem::keyEvent(e);
    const int current = currentIndex();
    const int last = int(buttons.size()) - 1;

    switch (int(e.key)) {
    case tui::Up:       // contained: no directional navigation from here
        select(buttons.at(qMax(0, current - 1)), /*byUser=*/true);
        return true;
    case tui::Down:
        select(buttons.at(qMin(last, current + 1)), /*byUser=*/true);
        return true;
    case tui::Home:
        select(buttons.first(), /*byUser=*/true);
        return true;
    case tui::End:
        select(buttons.last(), /*byUser=*/true);
        return true;
    case tui::Enter:
    case 0x20:   // Space -- the current one again
        buttons.at(qMax(0, current))->activate();
        return true;
    default:
        break;
    }
    return TuiItem::keyEvent(e);   // Left/Right/Tab bubble up
}
