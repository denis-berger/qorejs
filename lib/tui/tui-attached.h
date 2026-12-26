#pragma once

#include <QObject>
#include <QtQml>

#include <optional>

class TuiItem;

// What an item asks of the layout of its parent: the values of its Tui.*
// properties. An item without any has these defaults.
struct TuiLayoutHints {
    bool  fillWidth = false;
    bool  fillHeight = false;
    float preferredWidth = 0;    // 0: none, for these six
    float preferredHeight = 0;
    float minimumWidth = 0;
    float minimumHeight = 0;
    float maximumWidth = 0;
    float maximumHeight = 0;
    int   alignSelf = 0;         // TuiAttached::Align
    float flexGrow = -1;         // -1: none, for both
    float flexShrink = -1;
    float margins = 0;
    std::optional<float> leftMargin;   // else `margins`
    std::optional<float> topMargin;
    std::optional<float> rightMargin;
    std::optional<float> bottomMargin;
};

class TuiAttached : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Tui)
    QML_UNCREATABLE("Tui is an attached property provider")
    QML_ATTACHED(TuiAttached)

    Q_PROPERTY(bool fillWidth READ fillWidth WRITE setFillWidth NOTIFY fillWidthChanged)
    Q_PROPERTY(bool fillHeight READ fillHeight WRITE setFillHeight NOTIFY fillHeightChanged)
    Q_PROPERTY(float preferredWidth READ preferredWidth WRITE setPreferredWidth NOTIFY preferredWidthChanged)
    Q_PROPERTY(float preferredHeight READ preferredHeight WRITE setPreferredHeight NOTIFY preferredHeightChanged)
    Q_PROPERTY(float minimumWidth READ minimumWidth WRITE setMinimumWidth NOTIFY minimumWidthChanged)
    Q_PROPERTY(float minimumHeight READ minimumHeight WRITE setMinimumHeight NOTIFY minimumHeightChanged)
    Q_PROPERTY(float maximumWidth READ maximumWidth WRITE setMaximumWidth NOTIFY maximumWidthChanged)
    Q_PROPERTY(float maximumHeight READ maximumHeight WRITE setMaximumHeight NOTIFY maximumHeightChanged)
    Q_PROPERTY(Align alignSelf READ alignSelf WRITE setAlignSelf NOTIFY alignSelfChanged)
    Q_PROPERTY(float flexGrow READ flexGrow WRITE setFlexGrow NOTIFY flexGrowChanged)
    Q_PROPERTY(float flexShrink READ flexShrink WRITE setFlexShrink NOTIFY flexShrinkChanged)
    Q_PROPERTY(float margins READ margins WRITE setMargins NOTIFY marginsChanged)
    Q_PROPERTY(float leftMargin READ leftMargin WRITE setLeftMargin NOTIFY leftMarginChanged)
    Q_PROPERTY(float topMargin READ topMargin WRITE setTopMargin NOTIFY topMarginChanged)
    Q_PROPERTY(float rightMargin READ rightMargin WRITE setRightMargin NOTIFY rightMarginChanged)
    Q_PROPERTY(float bottomMargin READ bottomMargin WRITE setBottomMargin NOTIFY bottomMarginChanged)

public:
    // Layout enums, mirroring Yoga's YGJustify / YGAlign / YGFlexDirection /
    // YGWrap value-for-value (so setters are a plain static_cast).  Home of the
    // whole TUI layout vocabulary: referenced in QML as Tui.JustifyCenter,
    // Tui.AlignCenter, Tui.Row, Tui.NoWrap — and as the property type on both
    // TuiItem (justifyContent/alignItems/flexDirection/flexWrap) and the
    // attached alignSelf below.  Enumerators are prefixed so Justify and Align
    // don't collide on Center/FlexStart/FlexEnd when flattened into the type.
    enum Justify { JustifyFlexStart = 0, JustifyCenter = 1, JustifyFlexEnd = 2,
                   JustifySpaceBetween = 3, JustifySpaceAround = 4,
                   JustifySpaceEvenly = 5 };
    Q_ENUM(Justify)
    enum Align { AlignAuto = 0, AlignFlexStart = 1, AlignCenter = 2,
                 AlignFlexEnd = 3, AlignStretch = 4, AlignBaseline = 5,
                 AlignSpaceBetween = 6, AlignSpaceAround = 7,
                 AlignSpaceEvenly = 8 };
    Q_ENUM(Align)
    enum FlexDirection { Column = 0, ColumnReverse = 1, Row = 2,
                         RowReverse = 3 };
    Q_ENUM(FlexDirection)
    enum FlexWrap { NoWrap = 0, Wrap = 1, WrapReverse = 2 };
    Q_ENUM(FlexWrap)

    explicit TuiAttached(QObject* parent = nullptr);

    static TuiAttached* qmlAttachedProperties(QObject* object);

    const TuiLayoutHints& hints() const { return m_hints; }

    bool fillWidth() const;
    void setFillWidth(bool v);
    bool fillHeight() const;
    void setFillHeight(bool v);
    float preferredWidth() const;
    void setPreferredWidth(float v);
    float preferredHeight() const;
    void setPreferredHeight(float v);
    float minimumWidth() const;
    void setMinimumWidth(float v);
    float minimumHeight() const;
    void setMinimumHeight(float v);
    float maximumWidth() const;
    void setMaximumWidth(float v);
    float maximumHeight() const;
    void setMaximumHeight(float v);
    Align alignSelf() const;
    void setAlignSelf(Align v);
    float flexGrow() const;
    void setFlexGrow(float v);
    float flexShrink() const;
    void setFlexShrink(float v);
    float margins() const;
    void setMargins(float v);
    float leftMargin() const;
    void setLeftMargin(float v);
    float topMargin() const;
    void setTopMargin(float v);
    float rightMargin() const;
    void setRightMargin(float v);
    float bottomMargin() const;
    void setBottomMargin(float v);

signals:
    void fillWidthChanged();
    void fillHeightChanged();
    void preferredWidthChanged();
    void preferredHeightChanged();
    void minimumWidthChanged();
    void minimumHeightChanged();
    void maximumWidthChanged();
    void maximumHeightChanged();
    void alignSelfChanged();
    void flexGrowChanged();
    void flexShrinkChanged();
    void marginsChanged();
    void leftMarginChanged();
    void topMarginChanged();
    void rightMarginChanged();
    void bottomMarginChanged();

private:
    void triggerLayout();

    TuiLayoutHints m_hints;
};
