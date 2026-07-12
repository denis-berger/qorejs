#pragma once

#include <QHttpServer>
#include <QHttpServerRequest>
#include <QHttpServerResponse>
#include <QObject>
#include <QTcpServer>
#include <QJSValue>
#include <QtQmlIntegration>

class EventTracker;
class QQmlEngine;

// JS-facing QHttpServer wrapper (composition — QHttpServer is `final`, so unlike
// JsTcpServer we can't subclass it; cf. quirk #19 for the QDBusInterface analog).
// One `.so`, two doors:
//   - JS:   `const Http = require('qore:httpserver'); const s = new Http.HttpServer()`
//   - QML:  `import Qore.HttpServer`  ->  `HttpServer { ... }`
//
// Qt's `route(path, method, functor)` is templated on a C++ functor type, so JS
// can't hand one in directly. This wrapper owns a fixed C++ signature and
// forwards: it stashes the JS handler (captured by value in the route functor)
// and, per request, builds a plain JS request object, calls the handler, and
// converts the return value into a QHttpServerResponse. The idiom mirrors
// DbusSignalRelay (`lib/qt-bindings/dbus/js-dbus-interface.cpp`) — a C++ object
// holding a QJSValue callback + the engine pointer, invoked from an external
// event.
//
// Synchronous handlers only in v1: a route functor runs on the server's owner
// thread, which is the engine (main) thread — safe to touch V4. Async handlers
// (returning a Promise -> QFuture<QHttpServerResponse>) are a later slice.
//
// Qt 6.8 dropped the convenience `QHttpServer::listen()`; the only transport
// path is `QAbstractHttpServer::bind(QTcpServer*)`. So listen() owns a
// QTcpServer, listens it, and binds it to the wrapped QHttpServer.
class JsHttpServer : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(HttpServer)

public:
    static void setTracker(EventTracker* t) { s_tracker = t; }
    static void setEngine(QQmlEngine* e)    { s_engine = e; }

    Q_INVOKABLE explicit JsHttpServer(QObject* parent = nullptr);
    ~JsHttpServer() override;

    // Generic route registration. `method` is one of
    // GET|POST|PUT|DELETE|PATCH|HEAD|OPTIONS|ANY (case-insensitive).
    Q_INVOKABLE bool route(const QString& method,
                           const QString& pathPattern,
                           const QJSValue& handler);

    // Verb conveniences. (`delete` is a JS reserved word, so the DELETE
    // convenience is exposed as `del`.)
    Q_INVOKABLE bool get(const QString& path, const QJSValue& handler);
    Q_INVOKABLE bool post(const QString& path, const QJSValue& handler);
    Q_INVOKABLE bool put(const QString& path, const QJSValue& handler);
    Q_INVOKABLE bool del(const QString& path, const QJSValue& handler);
    Q_INVOKABLE bool patch(const QString& path, const QJSValue& handler);
    Q_INVOKABLE bool head(const QString& path, const QJSValue& handler);
    Q_INVOKABLE bool options(const QString& path, const QJSValue& handler);

    // Binds a fresh QTcpServer on host:port (0 = any available) and returns the
    // bound port. Retains the auto-quit tracker while listening.
    Q_INVOKABLE quint16 listen(const QString& host = QStringLiteral("0.0.0.0"),
                               int port = 0);
    Q_INVOKABLE void close();
    Q_INVOKABLE bool isListening() const;
    Q_INVOKABLE quint16 serverPort() const;

private:
    bool addRoute(QHttpServerRequest::Method method,
                  const QString& pathPattern,
                  const QJSValue& handler);

    // Builds a plain JS request object and calls the handler; converts the
    // return value into an HTTP response. Runs on the server's owner thread.
    QHttpServerResponse dispatch(const QJSValue& handler,
                                 const QHttpServerRequest& req);

    QJSValue buildRequestObject(const QHttpServerRequest& req);
    QHttpServerResponse buildResponse(const QJSValue& result);

    static QHttpServerRequest::Method methodFromString(const QString& method, bool& ok);
    static QString methodToString(QHttpServerRequest::Method m);

    void retainTracker();
    void releaseTracker();

    static thread_local EventTracker* s_tracker;
    static thread_local QQmlEngine*   s_engine;

    QHttpServer* m_server;   // heap, parented to this (Qt owns it)
    QTcpServer*  m_tcp = nullptr;
    bool m_retained = false;
};
