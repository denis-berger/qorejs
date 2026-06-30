#pragma once

#include "../tui-item.h"
#include "../tui-painter.h"

#include <QVariantList>

class TuiLabelAppearance;  // C++ default appearance (defined in label.cpp)

// Model-B canonical host for Label.  Fast path (no skin, no children): inline
// measure + paint, zero overhead.  Delegate path: internal appearance child.
class TuiLabel : public TuiItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(Label)

    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(int fg READ fg WRITE setFg NOTIFY fgChanged)
    Q_PROPERTY(int bg READ bg WRITE setBg NOTIFY bgChanged)
    Q_PROPERTY(bool wrap READ wrap WRITE setWrap NOTIFY wrapChanged)
    Q_PROPERTY(int lineCount READ lineCount NOTIFY lineCountChanged)
    // Per-character style overrides: array of { start, length, fg?, bg?, attrs? }
    // in UTF-16 index space.  Honored in the non-wrap path (ignored with wrap).
    Q_PROPERTY(QVariantList spans READ spans WRITE setSpans NOTIFY spansChanged)
    // BBCode markup that compiles (once, on assignment) into `text` (tags
    // stripped) + `spans` (compiled).  Tags: [b][dim][i][u][rev] (attrs),
    // [fg=#RRGGBB][bg=#RRGGBB] (color), [/x] or [/] to close (lenient pop).
    // `[[` is a literal `[`; unknown tags pass through verbatim.  Setting it
    // writes through `text` and `spans`, so this is high-level sugar over those
    // two — last-write-wins if you mix them, and hand-setting `text` afterward
    // leaves the compiled spans in place (same footgun `spans` already has).
    Q_PROPERTY(QString markup READ markup WRITE setMarkup NOTIFY markupChanged)

public:
    explicit TuiLabel(QObject* parent = nullptr);

    QString text() const;
    void    setText(const QString& v);
    int     fg() const;
    void    setFg(int v);
    int     bg() const;
    void    setBg(int v);
    bool    wrap() const;
    void    setWrap(bool v);
    int     lineCount() const;
    void    setLineCount(int v);   // internal: updated from measure/paint
    QVariantList spans() const;
    void    setSpans(const QVariantList& v);
    QString markup() const;
    void    setMarkup(const QString& v);

    // Resolved spans (parsed from the `spans` property), for the paint path.
    const QList<TuiPainter::StyleSpan>& resolvedSpans() const { return m_spans; }

    void paint(tui::CellBuffer& buf, tui::ColorTier tier) override;

signals:
    void textChanged();
    void fgChanged();
    void bgChanged();
    void wrapChanged();
    void lineCountChanged();
    void spansChanged();
    void markupChanged();

protected:
    QString  skinRoleName() const override { return QStringLiteral("Label"); }
    TuiItem* createDefaultAppearance() override;

private:
    QString  m_text;
    int      m_fg = -1;   // -1 = terminal default
    int      m_bg = -1;
    bool     m_wrap = false;
    int      m_lineCount = 1;
    QVariantList                 m_spansRaw;   // as assigned (for the getter)
    QList<TuiPainter::StyleSpan>  m_spans;     // parsed (for paint)
    QString  m_markup;   // BBCode source (the `markup` getter returns this)
};
