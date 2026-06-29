#pragma once

#include "../tui-item.h"
#include <QStringList>
#include <QVariantList>

class TuiListAppearance;  // C++ default appearance (defined in list.cpp)

// Model-B canonical host for List.
class TuiList : public TuiItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(List)

    Q_PROPERTY(QStringList model READ model WRITE setModel NOTIFY modelChanged)
    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentIndexChanged)
    Q_PROPERTY(QString currentItem READ currentItem NOTIFY currentItemChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int fg READ fg WRITE setFg NOTIFY fgChanged)
    Q_PROPERTY(int bg READ bg WRITE setBg NOTIFY bgChanged)
    Q_PROPERTY(int selectedFg READ selectedFg WRITE setSelectedFg NOTIFY selectedFgChanged)
    Q_PROPERTY(int selectedBg READ selectedBg WRITE setSelectedBg NOTIFY selectedBgChanged)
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
    int         currentIndex() const;
    void        setCurrentIndex(int v);
    QString     currentItem() const;
    int         count() const;
    int         fg() const;
    void        setFg(int v);
    int         bg() const;
    void        setBg(int v);
    int         selectedFg() const;
    void        setSelectedFg(int v);
    int         selectedBg() const;
    void        setSelectedBg(int v);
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

    int     prefixCellWidth() const;
    Q_INVOKABLE int  scrollOffset() const { return m_scrollOffset; }
    Q_INVOKABLE bool prefixIsExplicit() const { return m_prefixExplicit; }

    void paint(tui::CellBuffer& buf, tui::ColorTier tier) override;
    bool keyEvent(const tui::KeyEvent& e) override;
    void mousePressEvent(TuiMouseEvent* event) override;
    void wheelEvent(TuiMouseEvent* event) override;

signals:
    void modelChanged();
    void currentIndexChanged();
    void currentItemChanged();
    void countChanged();
    void fgChanged();
    void bgChanged();
    void selectedFgChanged();
    void selectedBgChanged();
    void prefixChanged();
    void highlightRangesChanged();
    void highlightFgChanged();
    void highlightBgChanged();
    void highlightAttrsChanged();
    void accepted();

protected:
    QString  skinRoleName() const override { return QStringLiteral("List"); }
    TuiItem* createDefaultAppearance() override;

private:
    void ensureVisible();

    QStringList m_model;
    int         m_currentIndex = 0;
    int         m_fg = -1;
    int         m_bg = -1;
    int         m_selectedFg = -1;
    int         m_selectedBg = -1;
    QString     m_prefix = QStringLiteral("> ");
    bool        m_prefixExplicit = false;  // set true once `prefix` is assigned
    int         m_scrollOffset = 0;
    QVariantList m_highlightRanges;
    int         m_highlightFg = -1;
    int         m_highlightBg = -1;
    int         m_highlightAttrs = 0;
};
