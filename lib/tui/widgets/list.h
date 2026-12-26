#pragma once

#include "row-view.h"
#include <QStringList>
#include <QVariantList>

// A list of texts, one of them the current one.
class TuiList : public TuiRowView {
    Q_OBJECT
    QML_NAMED_ELEMENT(List)

    Q_PROPERTY(QStringList model READ model WRITE setModel NOTIFY modelChanged)
    Q_PROPERTY(QString currentItem READ currentItem NOTIFY currentItemChanged)
    Q_PROPERTY(QString prefix READ prefix WRITE setPrefix NOTIFY prefixChanged)
    // Per-row matched-character positions (index-aligned to `model`): an array
    // whose element i is an array of UTF-16 indices to emphasize in row i.
    // Drawn with highlightFg/Bg/Attrs over each row's base style.
    Q_PROPERTY(QVariantList highlightRanges READ highlightRanges WRITE setHighlightRanges NOTIFY highlightRangesChanged)
    Q_PROPERTY(int highlightFg READ highlightFg WRITE setHighlightFg NOTIFY highlightFgChanged)
    Q_PROPERTY(int highlightBg READ highlightBg WRITE setHighlightBg NOTIFY highlightBgChanged)
    Q_PROPERTY(int highlightAttrs READ highlightAttrs WRITE setHighlightAttrs NOTIFY highlightAttrsChanged)

public:
    explicit TuiList(QObject* parent = nullptr);

    QStringList model() const;
    void        setModel(const QStringList& v);
    QString     currentItem() const;
    QString     prefix() const;
    void        setPrefix(const QString& v);
    QVariantList highlightRanges() const;
    void        setHighlightRanges(const QVariantList& v);
    int         highlightFg() const;
    void        setHighlightFg(int v);
    int         highlightBg() const;
    void        setHighlightBg(int v);
    int         highlightAttrs() const;
    void        setHighlightAttrs(int v);

    Q_INVOKABLE bool prefixIsExplicit() const { return m_prefixExplicit; }

signals:
    void modelChanged();
    void currentItemChanged();
    void prefixChanged();
    void highlightRangesChanged();
    void highlightFgChanged();
    void highlightBgChanged();
    void highlightAttrsChanged();
    void accepted();

protected:
    QString skinRoleName() const override { return QStringLiteral("List"); }
    int     rowCount() const override { return m_model.size(); }
    int     rowWidth() const override;
    void    drawRow(TuiPainter* p, int line, int index, const tui::Style& style) override;
    void    rowEntered() override { emit accepted(); }
    void    emitCurrentChanged() override;

private:
    QStringList m_model;
    QString     m_prefix = QStringLiteral("> ");
    bool        m_prefixExplicit = false;  // set true once `prefix` is assigned
    QVariantList m_highlightRanges;
    int         m_highlightFg = -1;
    int         m_highlightBg = -1;
    int         m_highlightAttrs = 0;
};
