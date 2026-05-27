#pragma once

#include <QObject>
#include <QQmlListProperty>
#include <QQmlParserStatus>
#include <QVector>

#include <yoga/Yoga.h>

#include <QChildEvent>

namespace tui {
class CellBuffer;
enum class ColorTier;
}

class TuiAttached;
class TuiScreenBase;

class TuiItem : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    Q_PROPERTY(int x READ x WRITE setX NOTIFY xChanged)
    Q_PROPERTY(int y READ y WRITE setY NOTIFY yChanged)
    Q_PROPERTY(int width READ width WRITE setWidth NOTIFY widthChanged)
    Q_PROPERTY(int height READ height WRITE setHeight NOTIFY heightChanged)
    Q_PROPERTY(bool visible READ isVisible WRITE setVisible NOTIFY visibleChanged)
    Q_PROPERTY(bool focus READ focus WRITE setFocus NOTIFY focusChanged)
    Q_PROPERTY(bool activeFocus READ hasActiveFocus NOTIFY activeFocusChanged)
    Q_PROPERTY(QQmlListProperty<QObject> data READ data CONSTANT)
    Q_PROPERTY(QQmlListProperty<TuiItem> children READ children CONSTANT)
    Q_PROPERTY(QQmlListProperty<QObject> resources READ resources CONSTANT)
    Q_CLASSINFO("DefaultProperty", "data")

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
    bool focus() const;
    void setFocus(bool v);
    bool hasActiveFocus() const;

    QQmlListProperty<QObject> data();
    QQmlListProperty<TuiItem> children();
    QQmlListProperty<QObject> resources();
    int     childCount() const;
    TuiItem* childAt(int i) const;
    virtual void insertChild(int index, TuiItem* child);

    YGNodeRef yogaNode() const { return m_ygNode; }

    void classBegin() override;
    void componentComplete() override;

    void scheduleLayout();

    virtual void paint(tui::CellBuffer& buf, tui::ColorTier tier);
    virtual bool clipsChildren() const;
    virtual bool acceptsTab() const;

    // Propagate computed Yoga layout into m_x/m_y/m_width/m_height.
    virtual void applyLayoutResults();

    // Read TuiAttached properties and push them to the Yoga node.
    void applyAttachedProps();

signals:
    void xChanged();
    void yChanged();
    void widthChanged();
    void heightChanged();
    void visibleChanged();
    void focusChanged();
    void activeFocusChanged();
    void keyPressed(int key, const QString& text);

protected:
    void        scheduleRender();
    TuiScreenBase*  findScreen() const;

    // Called by the focus dispatch chain.  Base implementation emits
    // keyPressed(key, text).  Subclasses override to handle keys internally.
    virtual void keyEvent(int key, const QString& text);
    void childEvent(QChildEvent* event) override;

    QVector<TuiItem*> m_children;
    YGNodeRef m_ygNode = nullptr;
    int  m_x = 0;
    int  m_y = 0;
    int  m_width = 0;
    int  m_height = 0;

    friend class TuiScreenBase;
    friend class TuiRepeater;

private:
    static void    appendData(QQmlListProperty<QObject>* list, QObject* obj);
    static void    appendChild(QQmlListProperty<TuiItem>* list, TuiItem* item);
    static qsizetype childCountCb(QQmlListProperty<TuiItem>* list);
    static TuiItem* childAtCb(QQmlListProperty<TuiItem>* list, qsizetype index);
    static qsizetype resourceCountCb(QQmlListProperty<QObject>* list);
    static QObject* resourceAtCb(QQmlListProperty<QObject>* list, qsizetype index);

    void syncYogaChildren();
    void setActiveFocusInternal(bool v);
    bool m_visible = true;
    bool m_focus = false;
    bool m_activeFocus = false;
    bool m_complete = false;
    bool m_explicitWidth = false;
    bool m_explicitHeight = false;
    bool m_explicitX = false;
    bool m_explicitY = false;
    QVector<QObject*> m_resources;
};
