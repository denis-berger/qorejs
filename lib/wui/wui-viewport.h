#pragma once

#include <QObject>
#include <QPointer>
#include <QQmlParserStatus>
#include <QStringList>
#include <QVariantList>
#include <QtQmlIntegration>

class WuiPage;

// Which named breakpoint the browser's window is in (plans/020-wui.md §5.3) — for
// when the TREE must differ by screen size (drop a sidebar, swap a table for
// cards). Pure styling belongs in a stylesheet `@media` rule, which costs
// nothing; this costs one frame per crossing, never one per resize step: the
// browser evaluates the media queries itself (matchMedia) and reports only the
// index of the first one that matches.
//
//   Viewport { id: vp }      // default: "narrow" <600px, "medium" <1024px, else "wide"
//   Div { visible: vp.breakpoint !== "narrow"; … }
//   Viewport { breakpoints: [{ name: "phone", media: "(max-width: 480px)" }]; fallback: "desk" }
//
// One per Page. Per-viewer state: in a broadcast document it stays at
// `fallback` (there is no one window to follow).
class WuiViewport : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_NAMED_ELEMENT(Viewport)

    Q_PROPERTY(QVariantList breakpoints READ breakpoints WRITE setBreakpoints NOTIFY breakpointsChanged)
    Q_PROPERTY(QString fallback READ fallback WRITE setFallback NOTIFY fallbackChanged)
    Q_PROPERTY(QString breakpoint READ breakpoint NOTIFY breakpointChanged)

public:
    explicit WuiViewport(QObject* parent = nullptr);
    ~WuiViewport() override;

    QVariantList breakpoints() const { return m_breakpoints; }
    void setBreakpoints(const QVariantList& b);
    QString fallback() const { return m_fallback; }
    void setFallback(const QString& f);
    QString breakpoint() const;

    QStringList media() const;      // the queries, in order, for the browser
    int count() const { return int(m_breakpoints.size()); }
    void applyIndex(int index);     // first matching query, -1 for none

    void classBegin() override {}
    void componentComplete() override;

signals:
    void breakpointsChanged();
    void fallbackChanged();
    void breakpointChanged();

private:
    QVariantList m_breakpoints;
    QString m_fallback = QStringLiteral("wide");
    int m_index = -1;
    QPointer<WuiPage> m_page;
};
