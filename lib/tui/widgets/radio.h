#pragma once

#include "abstract-button.h"

class TuiRadioSet;

// One choice of several. The user can only select it. In a RadioSet the others are unchecked then.
class TuiRadioButton : public TuiAbstractButton {
    Q_OBJECT
    QML_NAMED_ELEMENT(RadioButton)

    Q_PROPERTY(bool checked READ checked WRITE setChecked NOTIFY checkedChanged)
    // Whether it shows the focus: in a RadioSet, which has it, the checked button does.
    Q_PROPERTY(bool highlighted READ highlighted NOTIFY highlightedChanged)

public:
    explicit TuiRadioButton(QObject* parent = nullptr);

    void    setText(const QString& v) override;
    bool    checked() const { return m_checked; }
    void    setChecked(bool v);
    bool    highlighted() const;

signals:
    void checkedChanged();
    void highlightedChanged();
    void toggled();
    void selected();   // user activated this button (RadioSet listens)

protected:
    QString skinRoleName() const override { return QStringLiteral("RadioButton"); }
    void    drawLook(TuiPainter* p) override;
    void    activate() override;

private:
    friend class TuiRadioSet;
    // The set it is in, for the exclusivity. Asked for each time: a button may move.
    TuiRadioSet* set() const;

    bool    m_checked = false;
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
    // Up, Down, Home and End select. Left and Right are not taken, they may move the focus.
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
