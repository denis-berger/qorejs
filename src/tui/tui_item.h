#pragma once

#include <QObject>
#include <QQmlListProperty>
#include <QQmlParserStatus>
#include <QVector>

namespace tui {
class CellBuffer;
enum class ColorTier;
}

class TuiScreen;

class TuiItem : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    Q_PROPERTY(int x READ x WRITE setX NOTIFY xChanged)
    Q_PROPERTY(int y READ y WRITE setY NOTIFY yChanged)
    Q_PROPERTY(int width READ width WRITE setWidth NOTIFY widthChanged)
    Q_PROPERTY(int height READ height WRITE setHeight NOTIFY heightChanged)
    Q_PROPERTY(bool visible READ isVisible WRITE setVisible NOTIFY visibleChanged)
    Q_PROPERTY(QQmlListProperty<TuiItem> children READ children CONSTANT)
    Q_CLASSINFO("DefaultProperty", "children")

public:
    explicit TuiItem(QObject* parent = nullptr);
    ~TuiItem() override;

    int  x() const;
    void setX(int v);
    int  y() const;
    void setY(int v);
    int  width() const;
    void setWidth(int v);
    int  height() const;
    void setHeight(int v);
    bool isVisible() const;
    void setVisible(bool v);

    QQmlListProperty<TuiItem> children();
    int     childCount() const;
    TuiItem* childAt(int i) const;

    void classBegin() override;
    void componentComplete() override;

    virtual void paint(tui::CellBuffer& buf, tui::ColorTier tier);

signals:
    void xChanged();
    void yChanged();
    void widthChanged();
    void heightChanged();
    void visibleChanged();

protected:
    void        scheduleRender();
    TuiScreen*  findScreen() const;

    QVector<TuiItem*> m_children;

private:
    static void    appendChild(QQmlListProperty<TuiItem>* list, TuiItem* item);
    static qsizetype childCountCb(QQmlListProperty<TuiItem>* list);
    static TuiItem* childAtCb(QQmlListProperty<TuiItem>* list, qsizetype index);

    int  m_x = 0;
    int  m_y = 0;
    int  m_width = 0;
    int  m_height = 0;
    bool m_visible = true;
    bool m_complete = false;
};
