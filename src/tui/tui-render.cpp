#include "tui-render.h"

#include "render/ansi-emitter.h"
#include "render/cell-buffer.h"
#include "render/unicode-width.h"

#include <QByteArray>
#include <QJSEngine>

// -----------------------------------------------------------------------------

static tui::ColorTier parseTier(const QString& s)
{
    if (s == QLatin1String("mono"))
        return tui::ColorTier::Mono;
    if (s == QLatin1String("16"))
        return tui::ColorTier::Ansi16;
    if (s == QLatin1String("256"))
        return tui::ColorTier::Ansi256;
    if (s == QLatin1String("truecolor"))
        return tui::ColorTier::Truecolor;
    return tui::detectColorTier();
}

// -----------------------------------------------------------------------------

static QString tierName(tui::ColorTier t)
{
    switch (t) {
    case tui::ColorTier::Mono:      return QStringLiteral("mono");
    case tui::ColorTier::Ansi16:    return QStringLiteral("16");
    case tui::ColorTier::Ansi256:   return QStringLiteral("256");
    case tui::ColorTier::Truecolor: return QStringLiteral("truecolor");
    }
    return QStringLiteral("truecolor");
}

// -----------------------------------------------------------------------------

static uint32_t colorFromJs(const QJSValue& v)
{
    if (!v.isNumber())
        return tui::ColorDefault;
    return uint32_t(v.toUInt()) & 0xFFFFFFu;
}

// -----------------------------------------------------------------------------

static uint8_t attrsFromJs(const QJSValue& v)
{
    if (!v.isNumber())
        return 0;
    return uint8_t(v.toInt() & 0xff);
}

// -----------------------------------------------------------------------------

static tui::ColorTier tierFromSpec(const QJSValue& spec)
{
    const QJSValue tierVal = spec.property(QStringLiteral("tier"));
    if (tierVal.isString())
        return parseTier(tierVal.toString());
    return tui::detectColorTier();
}

// -----------------------------------------------------------------------------

static void applyPuts(const QJSValue& puts, tui::CellBuffer& buf)
{
    if (!puts.isArray())
        return;
    const int n = puts.property(QStringLiteral("length")).toInt();
    for (int i = 0; i < n; ++i) {
        const QJSValue p = puts.property(i);
        const int     col   = p.property(QStringLiteral("col")).toInt();
        const int     row   = p.property(QStringLiteral("row")).toInt();
        const QString text  = p.property(QStringLiteral("text")).toString();
        const uint32_t fg   = colorFromJs(p.property(QStringLiteral("fg")));
        const uint32_t bg   = colorFromJs(p.property(QStringLiteral("bg")));
        const uint8_t  attrs = attrsFromJs(p.property(QStringLiteral("attrs")));
        buf.putString(col, row, text, fg, bg, attrs);
    }
}

// -----------------------------------------------------------------------------

QString TuiRender::render(const QJSValue& spec)
{
    const int cols = spec.property(QStringLiteral("cols")).toInt();
    const int rows = spec.property(QStringLiteral("rows")).toInt();
    if (cols <= 0 || rows <= 0)
        return QString();

    tui::ColorTier tier = tierFromSpec(spec);
    tui::CellBuffer buf(cols, rows);
    applyPuts(spec.property(QStringLiteral("puts")), buf);

    QByteArray out;
    tui::emitFull(buf, tier, out);
    return QString::fromUtf8(out);
}

// -----------------------------------------------------------------------------

QJSValue TuiRender::cellAt(const QJSValue& spec)
{
    const int cols = spec.property(QStringLiteral("cols")).toInt();
    const int rows = spec.property(QStringLiteral("rows")).toInt();
    if (cols <= 0 || rows <= 0)
        return QJSValue();

    tui::CellBuffer buf(cols, rows);
    applyPuts(spec.property(QStringLiteral("puts")), buf);

    const int col = spec.property(QStringLiteral("col")).toInt();
    const int row = spec.property(QStringLiteral("row")).toInt();

    const tui::Cell& cell = buf.cellAt(col, row);

    QJSEngine* eng = qjsEngine(this);
    if (!eng)
        return QJSValue();

    QJSValue obj = eng->newObject();
    obj.setProperty(QStringLiteral("ch"), int(cell.ch));
    obj.setProperty(QStringLiteral("attrs"), int(cell.attrs));

    if (cell.fg == tui::ColorDefault)
        obj.setProperty(QStringLiteral("fg"), QJSValue(QJSValue::NullValue));
    else
        obj.setProperty(QStringLiteral("fg"), int(cell.fg & 0xFFFFFFu));

    if (cell.bg == tui::ColorDefault)
        obj.setProperty(QStringLiteral("bg"), QJSValue(QJSValue::NullValue));
    else
        obj.setProperty(QStringLiteral("bg"), int(cell.bg & 0xFFFFFFu));

    return obj;
}

// -----------------------------------------------------------------------------

QString TuiRender::renderDiff(const QJSValue& spec)
{
    const QJSValue oldSpec = spec.property(QStringLiteral("old"));
    const QJSValue newSpec = spec.property(QStringLiteral("new"));

    const int oldCols = oldSpec.property(QStringLiteral("cols")).toInt();
    const int oldRows = oldSpec.property(QStringLiteral("rows")).toInt();
    const int newCols = newSpec.property(QStringLiteral("cols")).toInt();
    const int newRows = newSpec.property(QStringLiteral("rows")).toInt();
    if (oldCols <= 0 || oldRows <= 0 || newCols <= 0 || newRows <= 0)
        return QString();

    tui::ColorTier tier = tierFromSpec(spec);

    tui::CellBuffer oldBuf(oldCols, oldRows);
    applyPuts(oldSpec.property(QStringLiteral("puts")), oldBuf);

    tui::CellBuffer newBuf(newCols, newRows);
    applyPuts(newSpec.property(QStringLiteral("puts")), newBuf);

    QByteArray out;
    tui::emitDiff(oldBuf, newBuf, tier, out);
    return QString::fromUtf8(out);
}

// -----------------------------------------------------------------------------

QString TuiRender::detectPalette() const
{
    return tierName(tui::detectColorTier());
}

// -----------------------------------------------------------------------------

int TuiRender::textWidth(const QString& s) const
{
    int w = 0;
    for (uint32_t cp : tui::ucs4FromQString(s)) {
        int cw = tui::charWidth(cp);
        if (cw > 0)
            w += cw;
    }
    return w;
}
