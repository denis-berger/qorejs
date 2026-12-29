#pragma once

#include <QJSValue>

class QMetaObject;

// Copies the values of all enums of a class to a JS object. newQMetaObject() does that by itself, but
// not newQObject(), and the object of a plugin has none either (quirk #21).
void copyEnumsToJsValue(QJSValue& obj, const QMetaObject* mo);
