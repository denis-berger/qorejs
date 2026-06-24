#include "radio.h"

#include "tui/render/cell-buffer.h"
#include "tui/render/unicode-width.h"
#include "tui/input/key.h"

// -----------------------------------------------------------------------------

// 4-cell indicator: "(•) " / "( ) " (unicode) or "(*) " / "( ) " (ASCII).
static QString radioIndicator(bool checked, bool uni)
{
    QString g = checked ? (uni ? QStringLiteral("(•)") : QStringLiteral("(*)"))
                        : QStringLiteral("( )");
    return g + QLatin1Char(' ');
}

// -----------------------------------------------------------------------------

static float radioContentWidth(const QString& text)
{
    float w = 4;  // "(•) "
    for (uint32_t cp : tui::ucs4FromQString(text)) {
        int cw = tui::charWidth(cp);
        if (cw > 0)
            w += cw;
    }
    return w;
}

// -----------------------------------------------------------------------------
// TuiRadioButton: appearance (Model-B delegate path)

class TuiRadioButtonAppearance : public TuiItem {
public:
    explicit TuiRadioButtonAppearance(TuiRadioButton* host)
        : TuiItem(host), m_host(host) {
        YGNodeSetMeasureFunc(yogaNode(), measure);
    }

    static YGSize measure(YGNodeConstRef node, float, YGMeasureMode,
                          float, YGMeasureMode) {
        auto* a = static_cast<TuiRadioButtonAppearance*>(YGNodeGetContext(node));
        if (!a || !a->m_host) return {4, 1};
        return {radioContentWidth(a->m_host->text()), 1.0f};
    }

    void paint(tui::CellBuffer& buf, tui::ColorTier) override {
        if (!isVisible() || !m_host) return;
        tui::Style s = themed(tui::Role::Base, m_host->fg(), m_host->bg());
        if (m_host->highlighted()) s = focusStyle(s);
        QString ind = radioIndicator(m_host->checked(), unicodeGlyphs());
        auto* p = beginPaint(buf);
        p->text(0, 0, ind, s.fg, s.bg, s.attrs);
        p->text(4, 0, m_host->text(), s.fg, s.bg, s.attrs);
    }

    TuiRadioButton* m_host;
};

// -----------------------------------------------------------------------------
// TuiRadioButton: fast path

static YGSize radioMeasureFunc(YGNodeConstRef node, float, YGMeasureMode,
                               float, YGMeasureMode)
{
    auto* rb = static_cast<TuiRadioButton*>(YGNodeGetContext(node));
    if (!rb)
        return {4, 1};
    return {radioContentWidth(rb->text()), 1.0f};
}

// -----------------------------------------------------------------------------

TuiRadioButton::TuiRadioButton(QObject* parent)
    : TuiItem(parent)
{
    YGNodeSetMeasureFunc(yogaNode(), radioMeasureFunc);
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
    if (m_appearance) {
        markAppearanceDirty();
    } else {
        YGNodeMarkDirty(yogaNode());
        scheduleLayout();
    }
    emit textChanged();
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
    emit checkedChanged();
    emit highlightedChanged();   // highlight follows the checked button in a set
    scheduleRender();
    // A direct (programmatic) check must still enforce exclusivity through the
    // enclosing set. selectButton() is re-entrancy-guarded, so the setChecked()
    // calls it drives on the siblings (and back on us) don't recurse.
    if (v && m_set)
        m_set->selectButton(this, /*userInitiated=*/false);
}

// -----------------------------------------------------------------------------

// In a set, the checked button is "current"; it highlights while the set holds
// active focus. Standalone (no set), fall back to the button's own focus.
bool TuiRadioButton::highlighted() const
{
    return m_set ? (m_set->hasActiveFocus() && m_checked) : hasActiveFocus();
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

TuiItem* TuiRadioButton::createDefaultAppearance()
{
    return new TuiRadioButtonAppearance(this);
}

// -----------------------------------------------------------------------------

void TuiRadioButton::paint(tui::CellBuffer& buf, tui::ColorTier)
{
    if (m_appearance)
        return;
    if (!isVisible())
        return;
    tui::Style s = themed(tui::Role::Base, m_fg, m_bg);
    if (highlighted())
        s = focusStyle(s);
    QString ind = radioIndicator(m_checked, unicodeGlyphs());
    auto* p = beginPaint(buf);
    p->text(0, 0, ind, s.fg, s.bg, s.attrs);
    p->text(4, 0, m_text, s.fg, s.bg, s.attrs);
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
    activate();
    ev->setAccepted(true);
}

// -----------------------------------------------------------------------------

void TuiRadioButton::activate()
{
    bool was = m_checked;
    if (m_set) {
        m_set->selectButton(this, /*userInitiated=*/true);
    } else if (!m_checked) {
        m_checked = true;
        emit checkedChanged();
        scheduleRender();
    }
    if (!was)
        emit toggled();
    emit selected();
}

// -----------------------------------------------------------------------------
// TuiRadioSet

TuiRadioSet::TuiRadioSet(QObject* parent)
    : TuiItem(parent)
{
    YGNodeStyleSetFlexDirection(yogaNode(), YGFlexDirectionColumn);
    YGNodeStyleSetAlignItems(yogaNode(), YGAlignFlexStart);
}

// -----------------------------------------------------------------------------

int TuiRadioSet::currentIndex() const
{
    return m_currentIndex;
}

// -----------------------------------------------------------------------------

void TuiRadioSet::setCurrentIndex(int v)
{
    QVector<TuiRadioButton*> rs = radios();
    if (v < 0 || v >= rs.size())
        return;
    if (m_currentIndex == v && rs[v]->checked())
        return;
    selectButton(rs[v], /*userInitiated=*/true);
}

// -----------------------------------------------------------------------------

QString TuiRadioSet::currentValue() const
{
    QVector<TuiRadioButton*> rs = radios();
    if (m_currentIndex >= 0 && m_currentIndex < rs.size())
        return rs[m_currentIndex]->text();
    return {};
}

// -----------------------------------------------------------------------------

float TuiRadioSet::spacing() const
{
    return m_spacing;
}

// -----------------------------------------------------------------------------

void TuiRadioSet::setSpacing(float v)
{
    if (qFuzzyCompare(1.0f + m_spacing, 1.0f + v))
        return;
    m_spacing = v;
    YGNodeStyleSetGap(yogaNode(), YGGutterAll, v);
    scheduleLayout();
    emit spacingChanged();
}

// -----------------------------------------------------------------------------

void TuiRadioSet::componentComplete()
{
    TuiItem::componentComplete();
    YGNodeStyleSetGap(yogaNode(), YGGutterAll, m_spacing);

    // QML children are appended through the `data` default property, which
    // bypasses insertChild — so adopt them here, once the tree is built.
    // (insertChild() adopts radios added later, e.g. via Repeater.)
    QVector<TuiRadioButton*> rs = radios();
    for (TuiRadioButton* rb : rs)
        rb->m_set = this;

    // The set is the focusable; its active-focus changes flip the checked
    // button's highlight. (The activeFocusChanged itself re-renders the screen,
    // so the C++ appearances repaint; this notifies the QML twin's binding.)
    connect(this, &TuiItem::activeFocusChanged, this, [this]() {
        for (TuiRadioButton* rb : radios())
            emit rb->highlightedChanged();
    });

    // Establish the initial selection: honor a pre-checked child (first wins),
    // otherwise default to the first radio. Enforce exclusivity either way.
    int initial = -1;
    for (int i = 0; i < rs.size(); ++i) {
        if (rs[i]->checked()) {
            initial = i;
            break;
        }
    }
    if (initial < 0 && !rs.isEmpty())
        initial = 0;
    if (initial >= 0)
        selectButton(rs[initial], /*userInitiated=*/false);
}

// -----------------------------------------------------------------------------

void TuiRadioSet::insertChild(int index, TuiItem* child)
{
    TuiItem::insertChild(index, child);
    if (auto* rb = qobject_cast<TuiRadioButton*>(child))
        rb->m_set = this;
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

void TuiRadioSet::selectButton(TuiRadioButton* rb, bool userInitiated)
{
    if (m_inUpdate)
        return;            // re-entry from the setChecked() calls below
    QVector<TuiRadioButton*> rs = radios();
    int idx = rs.indexOf(rb);
    if (idx < 0)
        return;

    m_inUpdate = true;
    for (int i = 0; i < rs.size(); ++i)
        rs[i]->setChecked(i == idx);
    m_inUpdate = false;

    bool indexChanged = (m_currentIndex != idx);
    m_currentIndex = idx;
    if (indexChanged)
        emit currentIndexChanged();
    emit currentValueChanged();
    if (userInitiated && indexChanged)
        emit changed();
}

// -----------------------------------------------------------------------------

bool TuiRadioSet::keyEvent(const tui::KeyEvent& e)
{
    const int key = e.key;
    QVector<TuiRadioButton*> rs = radios();
    if (rs.isEmpty())
        return TuiItem::keyEvent(e);
    int cur = qBound(0, m_currentIndex, rs.size() - 1);

    switch (key) {
    case tui::Up:
        if (cur > 0)
            selectButton(rs[cur - 1], /*userInitiated=*/true);
        return true;   // contained: don't bubble to directional nav
    case tui::Down:
        if (cur < rs.size() - 1)
            selectButton(rs[cur + 1], /*userInitiated=*/true);
        return true;
    case tui::Home:
        selectButton(rs.first(), /*userInitiated=*/true);
        return true;
    case tui::End:
        selectButton(rs.last(), /*userInitiated=*/true);
        return true;
    case tui::Enter:
    case 0x20:   // Space — re-activate the current radio (selection already set)
        if (m_currentIndex >= 0 && m_currentIndex < rs.size())
            rs[m_currentIndex]->activate();
        return true;
    default:
        break;
    }
    return TuiItem::keyEvent(e);   // Left/Right/Tab bubble up
}
