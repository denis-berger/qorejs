#pragma once

#include <QJSValue>
#include <QObject>
#include <QtQmlIntegration>

// `Render` in QML: the buffer and the emitter without a screen, for tests.
class TuiRender : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Render)
    QML_SINGLETON

public:
    explicit TuiRender(QObject* parent = nullptr) : QObject(parent) {}

    // The bytes for all cells. spec:
    //   { cols, rows, tier?: "mono" | "16" | "256" | "truecolor",
    //     puts?: [{ col, row, text, fg?, bg?, attrs? }] }
    // Colors are 0xRRGGBB, null or undefined for that of the terminal. attrs: 1 bold, 2 dim, 4 italic,
    // 8 underline, 16 reverse.
    Q_INVOKABLE QString render(const QJSValue& spec);

    // One cell, { ch, fg, bg, attrs }: spec as above, with `col` and `row`. A color that is not set
    // is null.
    Q_INVOKABLE QJSValue cellAt(const QJSValue& spec);

    // The bytes for a change: { old: { cols, rows, puts? }, new: { cols, rows, puts? }, tier? }.
    Q_INVOKABLE QString renderDiff(const QJSValue& spec);

    // Which tier the environment says, read anew each time.
    Q_INVOKABLE QString detectPalette() const;

    // Always true.
    Q_INVOKABLE bool hasDiffSupport() const { return true; }

    // The cells a text takes, for a widget in QML that has to know its size.
    Q_INVOKABLE int textWidth(const QString& s) const;
};
