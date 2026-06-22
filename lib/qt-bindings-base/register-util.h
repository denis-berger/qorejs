#pragma once

#include <QJSValue>

class QMetaObject;

// Copy all Q_ENUM values from a class metaobject onto an existing JS object.
// Used for singletons registered via newQObject() (and namespace objects built
// by binding-plugin entrypoints), which don't surface enums automatically the
// way newQMetaObject() does. Shared by register-all.cpp and the Qore.* plugin
// entrypoints (V4 quirk #21).
void copyEnumsToJsValue(QJSValue& obj, const QMetaObject* mo);
