#include "label.h"

#include "tui/render/cell-buffer.h"   // tui::AttrBold / AttrDim / …
#include "tui/render/unicode-width.h"

#include <QVariantMap>

// -----------------------------------------------------------------------------

// Parse a `spans` QVariantList ({ start, length, fg?, bg?, attrs? } maps) into
// resolved StyleSpans.  Missing fg/bg default to -1 (no override), attrs to 0.
static QList<TuiPainter::StyleSpan> parseSpans(const QVariantList& list)
{
    QList<TuiPainter::StyleSpan> out;
    out.reserve(list.size());
    for (const QVariant& v : list) {
        const QVariantMap m = v.toMap();
        TuiPainter::StyleSpan sp;
        sp.start  = m.value(QStringLiteral("start")).toInt();
        sp.length = m.value(QStringLiteral("length")).toInt();
        sp.fg     = m.contains(QStringLiteral("fg"))    ? m.value(QStringLiteral("fg")).toInt()    : -1;
        sp.bg     = m.contains(QStringLiteral("bg"))    ? m.value(QStringLiteral("bg")).toInt()    : -1;
        sp.attrs  = m.value(QStringLiteral("attrs")).toInt();
        if (sp.length > 0)
            out.append(sp);
    }
    return out;
}

// -----------------------------------------------------------------------------

// Parse a BBCode-style markup string into the stripped display text and a
// `spans` QVariantList (same shape as the `spans` property: {start,length,
// fg?,bg?,attrs?} in UTF-16 index space). Tags: [b][dim][i][u][rev] (attrs,
// OR-merged), [fg=#RRGGBB][bg=#RRGGBB] (color override). [/x] or [/] closes —
// lenient pop of the innermost open tag (no name match required, so crossed
// tags still resolve sensibly). `[[` is a literal `[`; any unknown tag (or a
// color tag with bad hex) passes through verbatim. Pure QString; host-agnostic.
//
// The compiled spans are non-overlapping runs of the *effective* style (open
// tags compose onto the current frame, close restores the prior one), so
// nesting works: "[b][fg=#FF0000]hi[/b][/fg]" ⇒ one span {0,2, fg=red, Bold}.
// Runs equal to the base style are omitted, so all-plain markup yields an empty
// span list (byte-identical to plain text on the paint path).
static void parseMarkup(const QString& in, QString& outText, QVariantList& outSpans)
{
    struct Eff { int fg = -1, bg = -1, attrs = 0; };  // effective run style
    QList<Eff> stack;                                  // frame to restore on close
    Eff cur;
    QString text;
    text.reserve(in.size());
    int runStart = 0;                                  // text index the run began at

    // Emit [runStart,pos) if it carries a non-base style, then start a new run.
    auto flush = [&](int pos) {
        if (pos > runStart && (cur.fg >= 0 || cur.bg >= 0 || cur.attrs)) {
            QVariantMap sp;
            sp.insert(QStringLiteral("start"),  runStart);
            sp.insert(QStringLiteral("length"), pos - runStart);
            if (cur.fg >= 0) sp.insert(QStringLiteral("fg"),    cur.fg);
            if (cur.bg >= 0) sp.insert(QStringLiteral("bg"),    cur.bg);
            if (cur.attrs)   sp.insert(QStringLiteral("attrs"), cur.attrs);
            outSpans.append(sp);
        }
        runStart = pos;
    };
    auto open = [&](const Eff& next) {
        flush(text.length());
        stack.append(cur);
        cur = next;
        runStart = text.length();
    };

    const int n = in.size();
    int i = 0;
    while (i < n) {
        if (in[i] != QLatin1Char('[')) { text += in[i]; ++i; continue; }
        if (i + 1 < n && in[i + 1] == QLatin1Char('[')) {   // `[[` → literal `[`
            text += QLatin1Char('[');
            i += 2;
            continue;
        }
        const int close = in.indexOf(QLatin1Char(']'), i + 1);
        if (close < 0) {                                     // no `]` → literal `[`
            text += in[i];
            ++i;
            continue;
        }
        const QString body = in.mid(i + 1, close - i - 1).trimmed();

        if (body.startsWith(QLatin1Char('/'))) {             // close — lenient pop
            if (!stack.isEmpty()) {
                flush(text.length());
                cur = stack.takeLast();
                runStart = text.length();
            } else {
                text += in.mid(i, close - i + 1);            // nothing open → verbatim
            }
        } else if (body == QLatin1String("b")) {
            Eff e = cur; e.attrs |= int(tui::AttrBold);      open(e);
        } else if (body == QLatin1String("dim")) {
            Eff e = cur; e.attrs |= int(tui::AttrDim);       open(e);
        } else if (body == QLatin1String("i")) {
            Eff e = cur; e.attrs |= int(tui::AttrItalic);    open(e);
        } else if (body == QLatin1String("u")) {
            Eff e = cur; e.attrs |= int(tui::AttrUnderline); open(e);
        } else if (body == QLatin1String("rev")) {
            Eff e = cur; e.attrs |= int(tui::AttrReverse);   open(e);
        } else if (body.startsWith(QLatin1String("fg=")) ||
                   body.startsWith(QLatin1String("bg="))) {
            const bool isFg = body.startsWith(QLatin1String("fg="));
            QString hex = body.mid(3).trimmed();
            if (hex.startsWith(QLatin1Char('#'))) hex = hex.mid(1);
            bool ok = false; const int rgb = hex.toInt(&ok, 16);
            if (ok) { Eff e = cur; (isFg ? e.fg : e.bg) = rgb; open(e); }
            else { text += in.mid(i, close - i + 1); }       // bad hex → verbatim
        } else {
            text += in.mid(i, close - i + 1);                // unknown tag → verbatim
        }
        i = close + 1;
    }
    flush(text.length());
    outText = text;
}

// -----------------------------------------------------------------------------

static int cellWidth(const QString& s)
{
    int w = 0;
    for (uint32_t cp : tui::ucs4FromQString(s)) {
        int cw = tui::charWidth(cp);
        if (cw > 0)
            w += cw;
    }
    return w;
}

// -----------------------------------------------------------------------------

// Greedy word-wrap of `text` into lines that each fit within `maxW` cells.
// Honors explicit '\n' breaks. A word longer than `maxW` is hard-broken across
// cells (never splitting a double-width cell). `maxW <= 0` ⇒ the text is
// returned unwrapped (one line per '\n'-delimited segment).
static QStringList wrapLines(const QString& text, int maxW)
{
    QStringList lines;
    const QStringList paragraphs = text.split(QLatin1Char('\n'));
    for (const QString& para : paragraphs) {
        if (maxW <= 0) {
            lines.append(para);
            continue;
        }

        QString line;
        int lineW = 0;
        const QStringList words = para.split(QLatin1Char(' '));
        for (int wi = 0; wi < words.size(); ++wi) {
            QString word = words[wi];
            int wordW = cellWidth(word);
            int sepW = line.isEmpty() ? 0 : 1;  // single space between words

            if (!line.isEmpty() && lineW + sepW + wordW > maxW) {
                lines.append(line);
                line.clear();
                lineW = 0;
                sepW = 0;
            }

            // A single word too wide for the line: hard-break it by cells.
            if (wordW > maxW) {
                if (!line.isEmpty()) {
                    lines.append(line);
                    line.clear();
                    lineW = 0;
                }
                QString chunk;
                int chunkW = 0;
                for (uint32_t cp : tui::ucs4FromQString(word)) {
                    int cw = tui::charWidth(cp);
                    if (cw < 0)
                        continue;
                    if (chunkW + cw > maxW && !chunk.isEmpty()) {
                        lines.append(chunk);
                        chunk.clear();
                        chunkW = 0;
                    }
                    char32_t c = cp;
                    chunk += QString::fromUcs4(&c, 1);
                    chunkW += cw;
                }
                line = chunk;
                lineW = chunkW;
                continue;
            }

            if (sepW) {
                line += QLatin1Char(' ');
                lineW += 1;
            }
            line += word;
            lineW += wordW;
        }
        lines.append(line);  // trailing (possibly empty) line of the paragraph
    }
    if (lines.isEmpty())
        lines.append(QString());
    return lines;
}

// -----------------------------------------------------------------------------

// Width-aware sizing shared by the fast path and the appearance. Returns the
// laid-out {usedWidth, lineCount} and stores lineCount back on the host.
static YGSize sizeLabel(TuiLabel* host, float availW, YGMeasureMode wMode)
{
    if (!host || host->text().isEmpty()) {
        if (host)
            host->setLineCount(1);
        return {0, 1};
    }
    if (!host->wrap()) {
        host->setLineCount(1);
        return {static_cast<float>(cellWidth(host->text())), 1.0f};
    }
    int maxW = (wMode == YGMeasureModeUndefined) ? 0 : static_cast<int>(availW);
    QStringList lines = wrapLines(host->text(), maxW);
    int usedW = 0;
    for (const QString& l : lines)
        usedW = qMax(usedW, cellWidth(l));
    host->setLineCount(lines.size());
    return {static_cast<float>(usedW), static_cast<float>(lines.size())};
}

// -----------------------------------------------------------------------------

// C++ default appearance for the Model-B delegate path.
class TuiLabelAppearance : public TuiItem {
public:
    explicit TuiLabelAppearance(TuiLabel* host)
        : TuiItem(host), m_host(host) {
        YGNodeSetMeasureFunc(yogaNode(), measure);
    }

    static YGSize measure(YGNodeConstRef node, float availW, YGMeasureMode wMode,
                          float, YGMeasureMode) {
        auto* a = static_cast<TuiLabelAppearance*>(YGNodeGetContext(node));
        if (!a) return {0, 1};
        return sizeLabel(a->m_host, availW, wMode);
    }

    void paint(tui::CellBuffer& buf, tui::ColorTier) override {
        if (!isVisible() || !m_host || m_host->text().isEmpty()) return;
        tui::Style s = themed(tui::Role::Base, m_host->fg(), m_host->bg());
        auto* p = beginPaint(buf);
        if (!m_host->wrap()) {
            p->styledText(0, 0, m_host->text(), s, m_host->resolvedSpans());
            return;
        }
        const QStringList lines = wrapLines(m_host->text(), width());
        for (int r = 0; r < lines.size() && r < height(); ++r)
            p->text(0, r, lines[r], s.fg, s.bg, s.attrs);
    }

    TuiLabel* m_host;
};

// -----------------------------------------------------------------------------
// Fast-path (inline) measure + paint

static YGSize labelMeasureFunc(YGNodeConstRef node, float availW, YGMeasureMode wMode,
                               float, YGMeasureMode)
{
    auto* label = static_cast<TuiLabel*>(YGNodeGetContext(node));
    return sizeLabel(label, availW, wMode);
}

// -----------------------------------------------------------------------------

TuiLabel::TuiLabel(QObject* parent)
    : TuiItem(parent)
{
    YGNodeSetMeasureFunc(yogaNode(), labelMeasureFunc);
}

// -----------------------------------------------------------------------------

QString TuiLabel::text() const
{
    return m_text;
}

// -----------------------------------------------------------------------------

void TuiLabel::setText(const QString& v)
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

int TuiLabel::fg() const
{
    return m_fg;
}

// -----------------------------------------------------------------------------

void TuiLabel::setFg(int v)
{
    if (m_fg == v)
        return;
    m_fg = v;
    emit fgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiLabel::bg() const
{
    return m_bg;
}

// -----------------------------------------------------------------------------

void TuiLabel::setBg(int v)
{
    if (m_bg == v)
        return;
    m_bg = v;
    emit bgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

bool TuiLabel::wrap() const
{
    return m_wrap;
}

// -----------------------------------------------------------------------------

void TuiLabel::setWrap(bool v)
{
    if (m_wrap == v)
        return;
    m_wrap = v;
    // Symmetric to setSpans: enabling wrap on a Label that already has spans
    // silently drops them (wrap-aware offsets are unimplemented) — warn here too.
    if (m_wrap && !m_spans.isEmpty())
        qWarning("Tui.Label: `spans` are ignored while `wrap` is true "
                 "(wrap-aware span offsets are unimplemented)");
    if (m_appearance) {
        markAppearanceDirty();
    } else {
        YGNodeMarkDirty(yogaNode());
        scheduleLayout();
    }
    emit wrapChanged();
}

// -----------------------------------------------------------------------------

int TuiLabel::lineCount() const
{
    return m_lineCount;
}

// -----------------------------------------------------------------------------

void TuiLabel::setLineCount(int v)
{
    if (m_lineCount == v)
        return;
    m_lineCount = v;
    emit lineCountChanged();
}

// -----------------------------------------------------------------------------

QVariantList TuiLabel::spans() const
{
    return m_spansRaw;
}

// -----------------------------------------------------------------------------

void TuiLabel::setSpans(const QVariantList& v)
{
    if (m_spansRaw == v)
        return;
    m_spansRaw = v;
    m_spans = parseSpans(v);   // parse once on assignment; paint stays cheap
    // spans only apply to the single-line (non-wrap) paint path; with wrap,
    // offsets across wrapped lines are unimplemented, so warn rather than
    // silently drop the emphasis (a wrap + spans Label would otherwise show none).
    if (!m_spans.isEmpty() && m_wrap)
        qWarning("Tui.Label: `spans` are ignored while `wrap` is true "
                 "(wrap-aware span offsets are unimplemented)");
    emit spansChanged();
    if (m_appearance)
        markAppearanceDirty();
    else
        scheduleRender();
}

// -----------------------------------------------------------------------------

QString TuiLabel::markup() const
{
    return m_markup;
}

// -----------------------------------------------------------------------------

void TuiLabel::setMarkup(const QString& v)
{
    if (m_markup == v)
        return;
    m_markup = v;
    // Compile once on assignment, then write through the two low-level props —
    // paint/measure stay untouched (they read m_text + m_spans). setText handles
    // layout invalidation + textChanged; setSpans handles the wrap-warn, render,
    // and spansChanged. Each early-returns if its value is unchanged, which is
    // correct (a markup change that leaves text/spans identical re-skins nothing).
    QString stripped;
    QVariantList raw;
    parseMarkup(v, stripped, raw);
    setText(stripped);
    setSpans(raw);
    emit markupChanged();
}

// -----------------------------------------------------------------------------

TuiItem* TuiLabel::createDefaultAppearance()
{
    return new TuiLabelAppearance(this);
}

// -----------------------------------------------------------------------------

void TuiLabel::paint(tui::CellBuffer& buf, tui::ColorTier)
{
    if (m_appearance)
        return;
    if (!isVisible() || m_text.isEmpty())
        return;
    tui::Style s = themed(tui::Role::Base, m_fg, m_bg);
    auto* p = beginPaint(buf);
    if (!m_wrap) {
        p->styledText(0, 0, m_text, s, m_spans);   // m_spans empty ⇒ plain path
        return;
    }
    const QStringList lines = wrapLines(m_text, width());
    for (int r = 0; r < lines.size() && r < height(); ++r)
        p->text(0, r, lines[r], s.fg, s.bg, s.attrs);
}
