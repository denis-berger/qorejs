#include "register-util.h"

#include <QMetaEnum>
#include <QMetaObject>

void copyEnumsToJsValue(QJSValue& obj, const QMetaObject* mo)
{
    for (int i = 0; i < mo->enumeratorCount(); ++i) {
        QMetaEnum e = mo->enumerator(i);
        for (int k = 0; k < e.keyCount(); ++k)
            obj.setProperty(e.key(k), e.value(k));
    }
}
