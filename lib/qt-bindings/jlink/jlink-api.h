#pragma once

#include "jlink-abi.h"

#include <QString>
#include <QStringList>

class QLibrary;

// libjlinkarm.so, opened at run time. One per process: the library has one global connection to a
// probe and no handle for it. Without the library load() is false, and errorString() names every
// path that was tried.
class JlinkApi {
public:
    static JlinkApi& instance();

    // Finds, opens and resolves. True at once when it is loaded, unless it is asked for another
    // library: a process has only one, so that fails.
    //
    // A path that was named, here or in $QOREJS_JLINK_LIB, is the only one tried. To get another
    // library in silence would be worse than a failure, and tests need a way to have none.
    bool load(const QString& explicitPath = QString());

    bool    isLoaded() const { return m_loaded; }
    QString libraryPath() const { return m_path; }
    QString errorString() const { return m_error; }

    // As the library tells it, 92401 for V9.24a; 0 when not loaded.
    int     version() const { return m_version; }
    // "V9.24a"; empty when not loaded.
    QString versionString() const;

    // Valid while isLoaded(). The optional ones may be null.
    struct Fns {
        // required
        jlink::FnOpenEx        openEx        = nullptr;
        jlink::FnClose         close         = nullptr;
        jlink::FnIsOpen        isOpen        = nullptr;
        jlink::FnExecCommand   execCommand   = nullptr;
        jlink::FnTifSelect     tifSelect     = nullptr;
        jlink::FnConnect       connect       = nullptr;
        jlink::FnRttControl    rttControl    = nullptr;
        jlink::FnRttRead       rttRead       = nullptr;
        jlink::FnRttWrite      rttWrite      = nullptr;
        // optional
        jlink::FnIsConnected   isConnected   = nullptr;
        jlink::FnSetSpeed      setSpeed      = nullptr;
        jlink::FnGetDllVersion getDllVersion = nullptr;
        jlink::FnSetLogFile    setLogFile    = nullptr;
        jlink::FnSetErrorOut   setErrorOut   = nullptr;
        jlink::FnSetWarnOut    setWarnOut    = nullptr;
        jlink::FnEmuGetNumDev  emuGetNumDev  = nullptr;
        jlink::FnEmuSelectSN   emuSelectSN   = nullptr;
    };
    const Fns& fns() const { return m_fns; }

    // Two sessions in one process would share, and corrupt, the one connection: the second fails.
    bool claimSession(QString* err);
    void releaseSession();
    bool sessionClaimed() const { return m_sessionClaimed; }

    // What load() tries, in this order.
    static QStringList searchPaths(const QString& explicitPath = QString());

    // The path that was named: `explicitPath`, else $QOREJS_JLINK_LIB, else "".
    static QString explicitPathFor(const QString& explicitPath);

private:
    JlinkApi() = default;

    // Tries JLINK_ and JLINKARM_ for each name: in V9.24.1 RTTERMINAL_* has the first only, the rest
    // has both.
    void* resolve(const char* base);

    // The library's messages go to qWarning() instead of stdout.
    void installOutputHandlers();

    QLibrary* m_lib = nullptr;
    bool      m_loaded = false;
    bool      m_sessionClaimed = false;
    int       m_version = 0;
    QString   m_path;
    QString   m_error;
    Fns       m_fns;
};
