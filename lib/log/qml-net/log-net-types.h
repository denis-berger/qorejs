#pragma once

#include <QtQml/qqmlregistration.h>

#include <qorelog/network-backend.h>

// Registers the plain-C++ NetworkBackend (QoreLog::Net) as the `Log.Net`
// element: `NetworkBackend { host: "10.0.0.2"; port: 5140; format: "json" }`.
struct NetworkBackendForeign {
    Q_GADGET
    QML_FOREIGN(QoreLog::NetworkBackend)
    QML_NAMED_ELEMENT(NetworkBackend)
};
