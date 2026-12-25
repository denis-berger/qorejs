#pragma once

#include "jlink-abi.h"

#include <QString>
#include <QStringList>

class QLibrary;

// JlinkApi — the runtime binding to SEGGER's libjlinkarm.so (plan §D3/§D4).
//
// PROCESS-WIDE SINGLETON, deliberately: libjlinkarm holds ONE global probe
// connection with no handle parameter, so there is no such thing as two
// independent J-Link sessions in one process. RttSession enforces that by
// refusing a second concurrent jlink-transport open().
//
// Never throws and never fails a build. `load()` returns false when the library
// is absent or unusable; `errorString()` then names every path tried, so a host
// can say "J-Link tools not found — use --tcp" instead of dying.
class JlinkApi {
public:
    static JlinkApi& instance();

    // Locate + dlopen + resolve. Idempotent: a second call with the library
    // already bound is a no-op returning true, unless it names another library:
    // a process has only one, so that fails.
    //
    // An EXPLICIT path — `explicitPath` (the open() option) or $QOREJS_JLINK_LIB
    // — is AUTHORITATIVE: if it fails to load, the search stops there rather
    // than falling through to the automatic locations. Naming a path and
    // silently getting a different library is worse than a clean failure, and
    // it is the only way a test on a machine that HAS the library can exercise
    // the library-absent path.
    bool load(const QString& explicitPath = QString());

    bool    isLoaded() const { return m_loaded; }
    QString libraryPath() const { return m_path; }
    QString errorString() const { return m_error; }

    // DLL version as reported by GetDLLVersion(), e.g. 92401 for V9.24a.
    // 0 when not loaded.
    int     version() const { return m_version; }
    // Human-readable "V9.24a"-style rendering of version(); empty when 0.
    QString versionString() const;

    // The resolved entry points. Only valid while isLoaded(). The `required`
    // set is guaranteed non-null once load() returned true; the optional ones
    // must be null-checked at each call site.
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

    // Process-global session guard. libjlinkarm holds ONE probe connection with
    // no handle parameter, so two concurrent native sessions in one process
    // would silently share — and corrupt — the same connection. claim() fails
    // rather than letting that happen. (An API wart inherited from the DLL, not
    // a design choice.)
    bool claimSession(QString* err);
    void releaseSession();
    bool sessionClaimed() const { return m_sessionClaimed; }

    // The candidate paths load() would try, in order. Exposed for the
    // library-absent error message and for tests. When an explicit path is in
    // play the list is exactly one entry long (see load()).
    static QStringList searchPaths(const QString& explicitPath = QString());

    // The explicit path in force, or "" — `explicitPath` if non-empty, else
    // $QOREJS_JLINK_LIB.
    static QString explicitPathFor(const QString& explicitPath);

private:
    JlinkApi() = default;

    // Resolve `base` trying BOTH the JLINK_ and JLINKARM_ prefixes. Verified on
    // V9.24.1: the RTTERMINAL_* entry points exist ONLY as JLINK_*, while the
    // connection-lifecycle ones carry both — so a single global prefix choice
    // resolves one group and not the other.
    void* resolve(const char* base);

    // Route the DLL's own diagnostics into qWarning() instead of stdout (§D6).
    void installOutputHandlers();

    QLibrary* m_lib = nullptr;
    bool      m_loaded = false;
    bool      m_sessionClaimed = false;
    int       m_version = 0;
    QString   m_path;
    QString   m_error;
    Fns       m_fns;
};
