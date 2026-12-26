#pragma once

#include "../tui-item.h"

class TuiRadioSet;

// A single mutually-exclusive choice. Selecting is one-way (radio semantics):
// Space/Enter or mouse press selects, never deselects. A RadioSet ancestor
// enforces exclusivity across siblings; a standalone RadioButton just selects.
class TuiRadioButton : public TuiItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(RadioButton)

    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(bool checked READ checked WRITE setChecked NOTIFY checkedChanged)
    // True when this button should draw its focus highlight: inside a RadioSet,
    // the checked button while the set has active focus; standalone, its own
    // active focus.  Read by the appearances (the set is the single focus stop).
    Q_PROPERTY(bool highlighted READ highlighted NOTIFY highlightedChanged)
    Q_PROPERTY(int fg READ fg WRITE setFg NOTIFY fgChanged)
    Q_PROPERTY(int bg READ bg WRITE setBg NOTIFY bgChanged)

public:
    explicit TuiRadioButton(QObject* parent = nullptr);

    QString text() const;
    void    setText(const QString& v);
    bool    checked() const;
    void    setChecked(bool v);
    bool    highlighted() const;
    int     fg() const;
    void    setFg(int v);
    int     bg() const;
    void    setBg(int v);

    bool keyEvent(const tui::KeyEvent& e) override;
    void mousePressEvent(TuiMouseEvent* event) override;

signals:
    void textChanged();
    void checkedChanged();
    void highlightedChanged();
    void fgChanged();
    void bgChanged();
    void toggled();
    void selected();   // user activated this button (RadioSet listens)

protected:
    QString skinRoleName() const override { return QStringLiteral("RadioButton"); }
    void    drawLook(TuiPainter* p) override;
    YGSize  measureLook(const tui::MeasureConstraint& c) override;

private:
    friend class TuiRadioSet;
    void activate();   // user select: check + notify
    // The set it is in, for the exclusivity. Asked for each time: a button may move.
    TuiRadioSet* set() const;

    QString m_text;
    bool    m_checked = false;
    int     m_fg = -1;
    int     m_bg = -1;
};

// Buttons below each other (like Vbox) of which one is checked. It may be none: before
// there are buttons, and after a script has unchecked the one that was.
class TuiRadioSet : public TuiItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(RadioSet)

    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentIndexChanged)
    Q_PROPERTY(QString currentValue READ currentValue NOTIFY currentValueChanged)

public:
    explicit TuiRadioSet(QObject* parent = nullptr);

    int     currentIndex() const;
    void    setCurrentIndex(int v);
    QString currentValue() const;

    void componentComplete() override;
    void childInserted(TuiItem* child) override;
    void childRemoved(TuiItem* child) override;
    // The set is the single focus stop: Up/Down/Home/End move+select among the
    // radios (radio groups select on move); Space/Enter re-activate the current
    // one.  Left/Right bubble for inter-control directional navigation.
    bool keyEvent(const tui::KeyEvent& e) override;

signals:
    void currentIndexChanged();
    void currentValueChanged();
    void changed();             // by the user only

private:
    friend class TuiRadioButton;
    QVector<TuiRadioButton*> radios() const;
    // Make `rb` the one that is checked.
    void select(TuiRadioButton* rb, bool byUser = false);
    // `rb` was checked or unchecked by a script.
    void buttonChanged(TuiRadioButton* rb);
    // There are other buttons now. Not at once: a Repeater takes all away before it adds
    // the new ones.
    void settleSoon();
    void settle();
    // Tell about another index or value.
    void publish();

    QPointer<TuiRadioButton> m_current;
    int     m_wantedIndex = 0;      // to select when nothing is checked, -1: leave it so
    int     m_shownIndex = -1;      // what the last signals were about
    QString m_shownValue;
    bool    m_inUpdate = false;     // the setChecked() calls are our own
    bool    m_settleSoon = false;
};
