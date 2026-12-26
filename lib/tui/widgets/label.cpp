#include "label.h"

#include "tui/render/cell-buffer.h"   // tui::AttrBold / AttrDim / …
#include "tui/render/unicode-width.h"

#include <QPointer>
#include <QRegularExpression>
#include <QVariantMap>

#include <utility>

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

// "#f80", "#ff8800", both also without the '#'. -1 if it is no color.
static int parseColor(QString hex)
{
    if (hex.startsWith(QLatin1Char('#')))
        hex.remove(0, 1);
    if (hex.size() == 3)
        for (int i = 2; i >= 0; --i)
            hex.insert(i, hex.at(i));
    static const QRegularExpression color(QStringLiteral("^[0-9a-fA-F]{6}$"));
    return color.match(hex).hasMatch() ? hex.toInt(nullptr, 16) : -1;
}

// -----------------------------------------------------------------------------

// Parse a BBCode-style markup string into the stripped display text and a
// `spans` QVariantList (same shape as the `spans` property: {start,length,
// fg?,bg?,attrs?} in UTF-16 index space). Tags: [b][dim][i][u][rev] (attrs,
// OR-merged), [fg=#RRGGBB][bg=#RRGGBB] or #RGB (color override). [/x] or [/] closes —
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
            const int rgb = parseColor(body.mid(3).trimmed());
            if (rgb >= 0) { Eff e = cur; (isFg ? e.fg : e.bg) = rgb; open(e); }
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

// Greedy word-wrap into lines that each fit in `width` cells. Honors explicit '\n'
// breaks. A word longer than that is hard-broken across cells (never splitting a
// double-width cell or a surrogate pair). `width <= 0`: only the '\n' break.
// Spaces collapse only at a break: runs inside a line are kept verbatim, and so is the
// indentation of a paragraph if its first word fits behind it.
QList<TuiLabel::Line> TuiLabel::breakLines(const QString& text, int width)
{
    QList<Line> lines;
    const int n = text.size();
    int paraStart = 0;
    while (true) {
        int newline = text.indexOf(QLatin1Char('\n'), paraStart);
        if (newline < 0)
            newline = n;
        int paraEnd = newline;
        if (newline < n && paraEnd > paraStart && text.at(paraEnd - 1) == QLatin1Char('\r'))
            --paraEnd;      // a text with CR LF

        if (width <= 0) {
            lines.append({paraStart, paraEnd - paraStart});
        } else {
            int lineStart = paraStart, lineEnd = paraStart, lineW = 0;
            auto emitLine = [&](int nextStart) {
                lines.append({lineStart, lineEnd - lineStart});
                lineStart = lineEnd = nextStart;
                lineW = 0;
            };
            auto endOfWord = [&](int start) {
                const int end = text.indexOf(QLatin1Char(' '), start);
                return end < 0 || end > paraEnd ? paraEnd : end;
            };
            auto cells = [&](int start, int end) {
                return tui::textWidth(text.mid(start, end - start));
            };

            int wordStart = paraStart;
            while (wordStart < paraEnd && text.at(wordStart) == QLatin1Char(' '))
                ++wordStart;
            const int indent = wordStart - paraStart;
            bool more = wordStart < paraEnd;    // else blank
            if (more && indent > 0) {
                const int wordEnd = endOfWord(wordStart);
                const int w = indent + cells(wordStart, wordEnd);
                if (w <= width) {
                    lineEnd = wordEnd;
                    lineW = w;
                    more = wordEnd < paraEnd;
                    wordStart = wordEnd + 1;
                }
            }
            while (more) {
                const int wordEnd = endOfWord(wordStart);
                const int wordW = cells(wordStart, wordEnd);
                if (lineEnd != lineStart && lineW + 1 + wordW > width)
                    emitLine(wordStart);

                if (wordW > width) {
                    // A single word too wide for the line: hard-break it by cells.
                    lineStart = wordStart;
                    int chunkW = 0;
                    for (int i = wordStart; i < wordEnd;) {
                        const bool pair = text.at(i).isHighSurrogate() && i + 1 < wordEnd
                                          && text.at(i + 1).isLowSurrogate();
                        const char32_t cp = pair
                            ? QChar::surrogateToUcs4(text.at(i), text.at(i + 1))
                            : text.at(i).unicode();
                        const int cw = tui::drawnWidth(cp);
                        if (chunkW + cw > width && i > lineStart) {
                            lineEnd = i;
                            emitLine(i);
                            chunkW = 0;
                        }
                        chunkW += cw;
                        i += pair ? 2 : 1;
                    }
                    lineEnd = wordEnd;
                    lineW = chunkW;
                } else if (lineEnd == lineStart) {
                    lineStart = wordStart;        // drop spaces left at a break
                    lineEnd = wordEnd;
                    lineW = wordW;
                } else {
                    lineEnd = wordEnd;            // includes the separating space(s)
                    lineW += 1 + wordW;
                }
                more = wordEnd < paraEnd;
                wordStart = wordEnd + 1;
            }
            lines.append({lineStart, lineEnd - lineStart});  // trailing (possibly empty)
        }

        if (newline >= n)
            break;
        paraStart = newline + 1;
    }
    return lines;
}

// -----------------------------------------------------------------------------

const QList<TuiLabel::Line>& TuiLabel::linesFor(int width) const
{
    width = m_wrap ? qMax(0, width) : 0;
    if (m_linesWidth != width) {
        m_lines = breakLines(m_text, width);
        m_linesWidth = width;
    }
    return m_lines;
}

// -----------------------------------------------------------------------------

QVariantList TuiLabel::lineRanges(int width) const
{
    QVariantList out;
    for (const Line& line : linesFor(width))
        out.append(QVariantMap{{QStringLiteral("start"), line.start},
                               {QStringLiteral("length"), line.length}});
    return out;
}

// -----------------------------------------------------------------------------

YGSize TuiLabel::measureLook(const tui::MeasureConstraint& c)
{
    const QList<Line>& lines = linesFor(c.wMode == YGMeasureModeUndefined ? 0 : int(c.availW));
    int width = 0;
    for (const Line& line : lines)
        width = qMax(width, tui::textWidth(m_text.mid(line.start, line.length)));
    return {float(width), float(lines.size())};
}

// -----------------------------------------------------------------------------

TuiLabel::TuiLabel(QObject* parent)
    : TuiItem(parent)
{
    useLookMeasure();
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
    textChangedShape();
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
    textChangedShape();
    emit wrapChanged();
}

// -----------------------------------------------------------------------------

int TuiLabel::lineCount() const
{
    return m_lineCount;
}

// -----------------------------------------------------------------------------

void TuiLabel::textChangedShape()
{
    m_linesWidth = -1;
    lookChanged();
}

// -----------------------------------------------------------------------------

enum { LineCountBit = 16 };

int TuiLabel::takeGeometryChanges()
{
    int changes = TuiItem::takeGeometryChanges();
    const int count = int(linesFor(lookRect().width()).size());
    if (std::exchange(m_lineCount, count) != count)
        changes |= LineCountBit;
    return changes;
}

// -----------------------------------------------------------------------------

void TuiLabel::emitGeometryChanges(int changes)
{
    const QPointer<TuiLabel> guard(this);
    TuiItem::emitGeometryChanges(changes);
    if (guard && (changes & LineCountBit))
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
    scheduleRender();
    emit spansChanged();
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
    // layout invalidation + textChanged; setSpans handles render and
    // spansChanged. Each early-returns if its value is unchanged, which is
    // correct (a markup change that leaves text/spans identical re-skins nothing).
    QString stripped;
    QVariantList raw;
    parseMarkup(v, stripped, raw);
    setText(stripped);
    setSpans(raw);
    emit markupChanged();
}

// -----------------------------------------------------------------------------

void TuiLabel::drawLook(TuiPainter* p)
{
    const tui::Style style = themed(tui::Role::Base, m_fg, m_bg);
    const QList<Line>& lines = linesFor(p->width());
    const QRect seen = p->visibleRect();
    const int end = qMin(int(lines.size()), seen.bottom() + 1);
    QList<TuiPainter::StyleSpan> spans;
    for (int row = seen.top(); row < end; ++row) {
        const Line& line = lines.at(row);
        spans.clear();
        for (TuiPainter::StyleSpan span : std::as_const(m_spans)) {
            if (qint64(span.start) + span.length <= line.start
                || span.start >= line.start + line.length)
                continue;
            span.start -= line.start;       // styledText() cuts it to the line
            spans.append(span);
        }
        p->styledText(0, row, m_text.mid(line.start, line.length), style, spans);
    }
}
