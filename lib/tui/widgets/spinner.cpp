#include "spinner.h"

#include <utility>

// -----------------------------------------------------------------------------

static const char* kDots[] = {
    "⠋", "⠙", "⠹", "⠸", "⠼", "⠴", "⠦", "⠧", "⠇", "⠏"
};
static const char* kLine[] = { "|", "/", "-", "\\" };
static const char* kBox[]  = { "◰", "◳", "◲", "◱" };
static const char* kStar[] = { "✶", "✸", "✹", "✺", "✹", "✷" };

struct FrameSet {
    const char* const* frames;
    int count;
};

// -----------------------------------------------------------------------------

static FrameSet frameSetFor(TuiSpinner::SpinnerStyle s)
{
    switch (s) {
    case TuiSpinner::Line: return { kLine, 4 };
    case TuiSpinner::Box:  return { kBox,  4 };
    case TuiSpinner::Star: return { kStar, 6 };
    case TuiSpinner::Dots:
    default:               return { kDots, 10 };
    }
}

// -----------------------------------------------------------------------------

// Which frames to draw: without unicode there are only those of Line.
static FrameSet frameSetOf(const TuiSpinner* spinner)
{
    return frameSetFor(spinner->unicodeGlyphs() ? spinner->style() : TuiSpinner::Line);
}

// -----------------------------------------------------------------------------

TuiSpinner::TuiSpinner(QObject* parent)
    : TuiItem(parent)
{
    useLookMeasure();
    m_timer = new QTimer(this);
    connect(m_timer, &QTimer::timeout, this, &TuiSpinner::advance);
}

// -----------------------------------------------------------------------------

bool TuiSpinner::running() const
{
    return m_running;
}

// -----------------------------------------------------------------------------

void TuiSpinner::setRunning(bool v)
{
    if (m_running == v)
        return;
    m_running = v;
    if (!v)
        m_timer->stop();
    emit runningChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

TuiSpinner::SpinnerStyle TuiSpinner::style() const
{
    return m_style;
}

// -----------------------------------------------------------------------------

void TuiSpinner::setStyle(SpinnerStyle v)
{
    if (m_style == v)
        return;
    m_style = v;
    m_frameIndex = 0;
    emit styleChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiSpinner::interval() const
{
    return m_interval;
}

// -----------------------------------------------------------------------------

void TuiSpinner::setInterval(int v)
{
    if (v < 1)
        v = 1;
    if (m_interval == v)
        return;
    m_interval = v;
    if (m_timer->isActive())
        m_timer->start(m_interval);
    emit intervalChanged();
}

// -----------------------------------------------------------------------------

int TuiSpinner::fg() const
{
    return m_fg;
}

// -----------------------------------------------------------------------------

void TuiSpinner::setFg(int v)
{
    if (m_fg == v)
        return;
    m_fg = v;
    emit fgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiSpinner::bg() const
{
    return m_bg;
}

// -----------------------------------------------------------------------------

void TuiSpinner::setBg(int v)
{
    if (m_bg == v)
        return;
    m_bg = v;
    emit bgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

void TuiSpinner::advance()
{
    if (!std::exchange(m_drawn, false)) {
        m_timer->stop();    // paint() starts it again
        return;
    }
    m_frameIndex = (m_frameIndex + 1) % frameSetOf(this).count;
    scheduleRender();
    emit frameIndexChanged();
}

// -----------------------------------------------------------------------------

QString TuiSpinner::frameText() const
{
    const FrameSet set = frameSetOf(this);
    return QString::fromUtf8(set.frames[m_frameIndex % set.count]);
}

// -----------------------------------------------------------------------------

YGSize TuiSpinner::measureLook(const tui::MeasureConstraint&)
{
    return {1.0f, 1.0f};
}

// -----------------------------------------------------------------------------

void TuiSpinner::paint(tui::CellBuffer& buf, tui::ColorTier tier)
{
    // Also with the look of a skin.
    m_drawn = true;
    if (m_running && !m_timer->isActive())
        m_timer->start(m_interval);
    TuiItem::paint(buf, tier);
}

// -----------------------------------------------------------------------------

void TuiSpinner::drawLook(TuiPainter* p)
{
    const tui::Style s = secondaryStyle(tui::Role::Accent, themed(tui::Role::Base, m_fg, m_bg));
    p->text(0, 0, frameText(), s.fg, s.bg, s.attrs);
}
