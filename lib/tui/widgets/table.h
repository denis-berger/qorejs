#pragma once

#include "row-view.h"
#include <QVariantList>

// Rows of cells in columns of a fixed width, one row the current one.
class TuiTable : public TuiRowView {
    Q_OBJECT
    QML_NAMED_ELEMENT(Table)

    Q_PROPERTY(QVariantList columns READ columns WRITE setColumns NOTIFY columnsChanged)
    Q_PROPERTY(QVariantList model READ model WRITE setModel NOTIFY modelChanged)
    Q_PROPERTY(QVariantMap currentItem READ currentItem NOTIFY currentItemChanged)
    Q_PROPERTY(bool showHeader READ showHeader WRITE setShowHeader NOTIFY showHeaderChanged)
    Q_PROPERTY(QString separator READ separator WRITE setSeparator NOTIFY separatorChanged)
    Q_PROPERTY(int headerFg READ headerFg WRITE setHeaderFg NOTIFY headerFgChanged)
    Q_PROPERTY(int headerBg READ headerBg WRITE setHeaderBg NOTIFY headerBgChanged)

public:
    explicit TuiTable(QObject* parent = nullptr);

    QVariantList columns() const;
    void         setColumns(const QVariantList& v);
    QVariantList model() const;
    void         setModel(const QVariantList& v);
    QVariantMap  currentItem() const;
    bool         showHeader() const;
    void         setShowHeader(bool v);
    QString      separator() const;
    void         setSeparator(const QString& v);

    int  headerFg() const;
    void setHeaderFg(int v);
    int  headerBg() const;
    void setHeaderBg(int v);

    Q_INVOKABLE int     totalWidth() const;
    Q_INVOKABLE int     colDefCount() const { return m_colDefs.size(); }
    Q_INVOKABLE QString colDefHeader(int i) const { return m_colDefs.value(i).header; }
    Q_INVOKABLE int     colDefWidth(int i) const { return m_colDefs.value(i).width; }
    Q_INVOKABLE QString colDefKey(int i) const { return m_colDefs.value(i).key; }
    Q_INVOKABLE int     separatorWidth() const { return m_separatorWidth; }

    // What a cell of the model says, as it is drawn: { text, fg, bg, attrs }, the text cut
    // to the width of its column and what the cell leaves open from `rowStyle`. For the
    // look of a skin; row -1 is the header.
    Q_INVOKABLE QVariantMap cellLook(int row, int column) const;

signals:
    void columnsChanged();
    void modelChanged();
    void currentItemChanged();
    void showHeaderChanged();
    void separatorChanged();
    void headerFgChanged();
    void headerBgChanged();
    void accepted();

protected:
    QString skinRoleName() const override { return QStringLiteral("Table"); }
    int     rowCount() const override { return m_model.size(); }
    int     headerRows() const override { return m_showHeader ? 1 : 0; }
    int     rowWidth() const override { return totalWidth(); }
    void    drawHeader(TuiPainter* p) override;
    void    drawRow(TuiPainter* p, int line, int index, const tui::Style& style) override;
    void    rowEntered() override { emit accepted(); }
    void    emitCurrentChanged() override;

private:
    struct ColDef {
        QString header;
        int     width = 10;
        QString key;
    };
    struct Cell {
        QString    text;
        tui::Style style;
    };

    void       parseColumns();
    tui::Style headerStyle() const;
    // A cell of the model, in a row that is drawn with `row`.
    Cell       cellOf(const QVariant& value, int width, const tui::Style& row) const;
    void       drawCells(TuiPainter* p, int line, const QVector<Cell>& cells,
                         const tui::Style& row);

    QVariantList     m_columns;
    QVariantList     m_model;
    QVector<ColDef>  m_colDefs;
    bool             m_showHeader = true;
    QString          m_separator = QStringLiteral(" ");
    int              m_headerFg = -1;
    int              m_headerBg = -1;
    int              m_separatorWidth = 1;
};
