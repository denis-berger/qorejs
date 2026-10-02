#pragma once

#include "wui-element.h"

#include <QPointer>

class WuiSync;

// The root of a Wui document (plans/wui.md §5.3 page chrome, §11.2). Owns the
// sync core: give it a `channel` and it mirrors its whole tree over it.
//
// `channel` is duck-typed so this plugin links nothing but Core+Qml: any
// QObject with a `send(text)` method and a `message(QString)` signal will do —
// in practice the server-side WebSocket wrapper `--serve-web` hands each
// session as an INITIAL property (the screen seam's ttyDevice shape). An
// optional `closed(...)` signal stops the sync and is re-emitted as `closed()`.
//
// `principal` is who the connection authenticated as (empty when the host has
// no credentials configured) — the document branches on it.
class WuiPage : public WuiElement {
    Q_OBJECT
    QML_NAMED_ELEMENT(Page)

    Q_PROPERTY(QStringList stylesheets MEMBER m_stylesheets NOTIFY stylesheetsChanged)
    Q_PROPERTY(QObject* channel READ channel WRITE setChannel NOTIFY channelChanged)
    Q_PROPERTY(QString principal MEMBER m_principal NOTIFY principalChanged)

public:
    explicit WuiPage(QObject* parent = nullptr);
    ~WuiPage() override;

    QObject* channel() const { return m_channel; }
    void setChannel(QObject* ch);

    void componentComplete() override;

    // WuiElement::focus() of an element under this page.
    void deliverFocus(WuiElement* el);

signals:
    void stylesheetsChanged();
    void channelChanged();
    void principalChanged();
    // The channel closed (the browser went away). The host tears the session
    // down; a document may also react.
    void closed();

private:
    void maybeStart();

    QStringList m_stylesheets;
    QPointer<QObject> m_channel;
    QString m_principal;
    WuiSync* m_sync = nullptr;
};
