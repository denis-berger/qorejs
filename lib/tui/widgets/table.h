#pragma once

#include "../tui-item.h"
#include <QVariantList>

class TuiTableAppearance;  // C++ default appearance (defined in table.cpp)

// Model-B canonical host for Table.
class TuiTable : public TuiItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(Table)

    Q_PROPERTY(QVariantList columns READ columns WRITE setColumns NOTIFY columnsChanged)
    Q_PROPERTY(QVariantList model READ model WRITE setModel NOTIFY modelChanged)
    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentIndexChanged)
    Q_PROPERTY(QVariantMap currentItem READ currentItem NOTIFY currentItemChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(bool showHeader READ showHeader WRITE setShowHeader NOTIFY showHeaderChanged)
    Q_PROPERTY(QString separator READ separator WRITE setSeparator NOTIFY separatorChanged)
    Q_PROPERTY(int fg READ fg WRITE setFg NOTIFY fgChanged)
    Q_PROPERTY(int bg READ bg WRITE setBg NOTIFY bgChanged)
    Q_PROPERTY(int selectedFg READ selectedFg WRITE setSelectedFg NOTIFY selectedFgChanged)
    Q_PROPERTY(int selectedBg READ selectedBg WRITE setSelectedBg NOTIFY selectedBgChanged)
    Q_PROPERTY(int headerFg READ headerFg WRITE setHeaderFg NOTIFY headerFgChanged)
    Q_PROPERTY(int headerBg READ headerBg WRITE setHeaderBg NOTIFY headerBgChanged)

public:
    explicit TuiTable(QObject* parent = nullptr);

    QVariantList columns() const;
    void         setColumns(const QVariantList& v);
    QVariantList model() const;
    void         setModel(const QVariantList& v);
    int          currentIndex() const;
    void         setCurrentIndex(int v);
    QVariantMap  currentItem() const;
    int          count() const;
    bool         showHeader() const;
    void         setShowHeader(bool v);
    QString      separator() const;
    void         setSeparator(const QString& v);

    int  fg() const;
    void setFg(int v);
    int  bg() const;
    void setBg(int v);
    int  selectedFg() const;
    void setSelectedFg(int v);
    int  selectedBg() const;
    void setSelectedBg(int v);
    int  headerFg() const;
    void setHeaderFg(int v);
    int  headerBg() const;
    void setHeaderBg(int v);

    Q_INVOKABLE int     totalWidth() const;
    Q_INVOKABLE int     scrollOffset() const { return m_scrollOffset; }
    Q_INVOKABLE int     colDefCount() const { return m_colDefs.size(); }
    Q_INVOKABLE QString colDefHeader(int i) const { return m_colDefs.value(i).header; }
    Q_INVOKABLE int     colDefWidth(int i) const { return m_colDefs.value(i).width; }
    Q_INVOKABLE QString colDefKey(int i) const { return m_colDefs.value(i).key; }
    Q_INVOKABLE int     separatorWidth() const { return m_separatorWidth; }

    void paint(tui::CellBuffer& buf, tui::ColorTier tier) override;
    bool keyEvent(int key, const QString& text) override;
    void mousePressEvent(TuiMouseEvent* event) override;
    void wheelEvent(TuiMouseEvent* event) override;

signals:
    void columnsChanged();
    void modelChanged();
    void currentIndexChanged();
    void currentItemChanged();
    void countChanged();
    void showHeaderChanged();
    void separatorChanged();
    void fgChanged();
    void bgChanged();
    void selectedFgChanged();
    void selectedBgChanged();
    void headerFgChanged();
    void headerBgChanged();
    void accepted();

private:
    struct ColDef {
        QString header;
        int     width = 10;
        QString key;
    };

    void ensureVisible();
    void parseColumns();

    QVariantList     m_columns;
    QVariantList     m_model;
    QVector<ColDef>  m_colDefs;
    int              m_currentIndex = 0;
    bool             m_showHeader = true;
    QString          m_separator = QStringLiteral(" ");
    int              m_fg = -1;
    int              m_bg = -1;
    int              m_selectedFg = -1;
    int              m_selectedBg = -1;
    int              m_headerFg = -1;
    int              m_headerBg = -1;
    int              m_scrollOffset = 0;
    int              m_separatorWidth = 1;

protected:
    QString  skinRoleName() const override { return QStringLiteral("Table"); }
    TuiItem* createDefaultAppearance() override;
};
