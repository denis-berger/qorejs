#pragma once

#include <QtQml/qqmlregistration.h>

#include <qorelog/network-backend.h>

// `import Log.Net` → NetworkBackend { host: "10.0.0.2"; port: 5140 }
struct NetworkBackendForeign {
    Q_GADGET
    QML_FOREIGN(QoreLog::NetworkBackend)
    QML_NAMED_ELEMENT(NetworkBackend)
};
