#pragma once

#include "../tui_item.h"

class TuiRadioButtonAppearance;  // C++ default appearance (defined in radio.cpp)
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

    void paint(tui::CellBuffer& buf, tui::ColorTier tier) override;
    bool keyEvent(int key, const QString& text) override;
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
    QString  skinRoleName() const override { return QStringLiteral("RadioButton"); }
    TuiItem* createDefaultAppearance() override;

private:
    friend class TuiRadioSet;
    void activate();   // user select: check + notify

    QString m_text;
    bool    m_checked = false;
    int     m_fg = -1;
    int     m_bg = -1;
    TuiRadioSet* m_set = nullptr;   // enclosing set, set when adopted (exclusivity)
};

// Container owning mutual exclusion across its RadioButton children. Lays them
// out vertically (like Vbox). Tracks the selected index/value.
class TuiRadioSet : public TuiItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(RadioSet)

    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentIndexChanged)
    Q_PROPERTY(QString currentValue READ currentValue NOTIFY currentValueChanged)
    Q_PROPERTY(float spacing READ spacing WRITE setSpacing NOTIFY spacingChanged)

public:
    explicit TuiRadioSet(QObject* parent = nullptr);

    int     currentIndex() const;
    void    setCurrentIndex(int v);
    QString currentValue() const;
    float   spacing() const;
    void    setSpacing(float v);

    void componentComplete() override;
    void insertChild(int index, TuiItem* child) override;
    // The set is the single focus stop: Up/Down/Home/End move+select among the
    // radios (radio groups select on move); Space/Enter re-activate the current
    // one.  Left/Right bubble for inter-control directional navigation.
    bool keyEvent(int key, const QString& text) override;

signals:
    void currentIndexChanged();
    void currentValueChanged();
    void changed();
    void spacingChanged();

private:
    friend class TuiRadioButton;
    QVector<TuiRadioButton*> radios() const;
    // Make `rb` the sole checked radio. `userInitiated` => also emit changed().
    // Re-entrancy-guarded so the per-child setChecked() it drives can't recurse.
    void selectButton(TuiRadioButton* rb, bool userInitiated);

    int   m_currentIndex = -1;
    float m_spacing = 0;
    bool  m_inUpdate = false;
};
