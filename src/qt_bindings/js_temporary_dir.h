#pragma once

#include <QObject>
#include <QTemporaryDir>

// JS-facing wrapper for QTemporaryDir. QTemporaryDir is a value type
// (no QObject base), so this wrapper holds a QTemporaryDir member and
// forwards all calls.
class JsTemporaryDir : public QObject {
    Q_OBJECT

public:
    Q_INVOKABLE JsTemporaryDir() : QObject(nullptr) {}
    Q_INVOKABLE explicit JsTemporaryDir(const QString& templatePath)
        : QObject(nullptr), m_dir(templatePath) {}

    Q_INVOKABLE bool    isValid() const                      { return m_dir.isValid(); }
    Q_INVOKABLE QString path() const                         { return m_dir.path(); }
    Q_INVOKABLE QString filePath(const QString& f) const     { return m_dir.filePath(f); }
    Q_INVOKABLE bool    autoRemove() const                   { return m_dir.autoRemove(); }
    Q_INVOKABLE void    setAutoRemove(bool b)                { m_dir.setAutoRemove(b); }
    Q_INVOKABLE bool    remove()                             { return m_dir.remove(); }
    Q_INVOKABLE QString errorString() const                  { return m_dir.errorString(); }

private:
    QTemporaryDir m_dir;
};
