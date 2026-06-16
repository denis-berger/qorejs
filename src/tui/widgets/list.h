#pragma once

#include "../tui_item.h"
#include <QStringList>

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

    int     prefixCellWidth() const;
    Q_INVOKABLE int  scrollOffset() const { return m_scrollOffset; }
    Q_INVOKABLE bool prefixIsExplicit() const { return m_prefixExplicit; }

    void paint(tui::CellBuffer& buf, tui::ColorTier tier) override;
    bool keyEvent(int key, const QString& text) override;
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
};
