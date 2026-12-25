#include "jlink-api.h"

#include <QByteArray>
#include <QDir>
#include <QFileInfo>
#include <QLibrary>
#include <QLoggingCategory>

namespace {

Q_LOGGING_CATEGORY(lcJlink, "qore.jlink")

// SEGGER's GetDLLVersion() packs the version as Mmmrr: 92401 == V9.24a.
constexpr int kMinVersion  = 50000;   // below this: refuse, untested
constexpr int kWarnVersion = 60000;   // below this: warn, but proceed

const char* const kRequired[] = {
    "OpenEx", "Close", "IsOpen", "ExecCommand", "TIF_Select", "Connect",
    "RTTERMINAL_Control", "RTTERMINAL_Read", "RTTERMINAL_Write",
};

// The DLL's diagnostics, which would otherwise land on stdout and shred a TUI's
// alt-screen (plan §D6). Free functions, since these are plain C callbacks.
void jlinkErrorOut(const char* msg)
{
    qCWarning(lcJlink, "libjlinkarm: %s", msg ? msg : "(null)");
}

void jlinkWarnOut(const char* msg)
{
    qCWarning(lcJlink, "libjlinkarm: %s", msg ? msg : "(null)");
}

} // namespace

JlinkApi& JlinkApi::instance()
{
    static JlinkApi api;
    return api;
}

QString JlinkApi::explicitPathFor(const QString& explicitPath)
{
    if (!explicitPath.isEmpty())
        return explicitPath;
    const QByteArray envLib = qgetenv("QOREJS_JLINK_LIB");
    return envLib.isEmpty() ? QString() : QString::fromLocal8Bit(envLib);
}

QStringList JlinkApi::searchPaths(const QString& explicitPath)
{
    // An explicitly named library is the WHOLE search — never a first guess we
    // quietly abandon. See the header comment on load().
    const QString pinned = explicitPathFor(explicitPath);
    if (!pinned.isEmpty())
        return {pinned};

    QStringList out;

    // $SEGGER_JLINK_PATH / $JLINK_PATH — an installation DIRECTORY. A hint,
    // not a pin: these commonly point at an install that may have moved.
    for (const char* var : {"SEGGER_JLINK_PATH", "JLINK_PATH"}) {
        const QByteArray dir = qgetenv(var);
        if (!dir.isEmpty())
            out << QDir(QString::fromLocal8Bit(dir)).filePath(
                QStringLiteral("libjlinkarm.so"));
    }

    // Bare soname — honours ld.so.conf / LD_LIBRARY_PATH, which covers the
    // .deb install. QLibrary expands this to libjlinkarm.so itself.
    out << QStringLiteral("jlinkarm");

    // The versioned /opt install, newest first. Descending sort puts
    // JLink_V924a ahead of the bare JLink symlink and of older versions.
    // Depth 1 only, which keeps the 32-bit x86/ subdir out of the running.
    QDir segger(QStringLiteral("/opt/SEGGER"));
    if (segger.exists()) {
        const auto dirs = segger.entryList({QStringLiteral("JLink*")},
                                           QDir::Dirs | QDir::NoDotAndDotDot,
                                           QDir::Name | QDir::Reversed);
        for (const QString& d : dirs) {
            const QString candidate =
                segger.filePath(d) + QStringLiteral("/libjlinkarm.so");
            if (QFileInfo::exists(candidate))
                out << candidate;
        }
    }

    // Last resort, the conventional prefixes.
    out << QStringLiteral("/usr/lib/libjlinkarm.so")
        << QStringLiteral("/usr/local/lib/libjlinkarm.so");

    out.removeDuplicates();
    return out;
}

void* JlinkApi::resolve(const char* base)
{
    // Try both prefixes — see the header comment. Verified on V9.24.1:
    // RTTERMINAL_* is JLINK_-only, the rest carry both.
    for (const char* prefix : {"JLINK_", "JLINKARM_"}) {
        const QByteArray sym = QByteArray(prefix) + base;
        if (void* p = reinterpret_cast<void*>(m_lib->resolve(sym.constData())))
            return p;
    }
    return nullptr;
}

bool JlinkApi::load(const QString& explicitPath)
{
    if (m_loaded) {
        const QFileInfo wanted(explicitPath);
        if (explicitPath.isEmpty() || explicitPath == m_path
            || (wanted.exists() && wanted.canonicalFilePath() == QFileInfo(m_path).canonicalFilePath()))
            return true;
        m_error = QStringLiteral("cannot use %1: this process has already loaded %2")
                      .arg(explicitPath, m_path);
        return false;
    }

    const QStringList candidates = searchPaths(explicitPath);
    QStringList tried;

    if (!m_lib)
        m_lib = new QLibrary;

    bool opened = false;
    for (const QString& c : candidates) {
        // For anything that looks like a path rather than a bare soname, check
        // existence first. QLibrary also probes a lib-prefixed variant of the
        // name, so its errorString for a missing /a/b/libfoo.so ends up naming
        // /a/b/liblibfoo.so — accurate for its last attempt, but misleading as
        // the message a user sees.
        if (c.contains(QLatin1Char('/')) && !QFileInfo::exists(c)) {
            tried << c;
            continue;
        }
        m_lib->setFileName(c);
        if (m_lib->load()) {
            opened = true;
            break;
        }
        tried << c;
    }

    if (!opened) {
        const QString pinned = explicitPathFor(explicitPath);
        m_error = pinned.isEmpty()
                      ? QStringLiteral("libjlinkarm.so not found; tried: %1")
                            .arg(tried.join(QStringLiteral(", ")))
                      : QStringLiteral("libjlinkarm.so could not be loaded from the "
                                       "explicitly requested path %1")
                            .arg(pinned);
        // Deliberately not logged: absence is an ordinary runtime state, and
        // errorString is how a caller learns about it. Logging here would print
        // on every open() retry.
        return false;
    }

    m_path = m_lib->fileName();

    // Required entry points — name the first missing one, don't just fail.
    for (const char* base : kRequired) {
        if (!resolve(base)) {
            m_error = QStringLiteral(
                          "%1: missing required symbol JLINK_%2 "
                          "(not a usable J-Link library?)")
                          .arg(m_path, QString::fromLatin1(base));
            m_lib->unload();
            return false;
        }
    }

    m_fns.openEx      = reinterpret_cast<jlink::FnOpenEx>(resolve("OpenEx"));
    m_fns.close       = reinterpret_cast<jlink::FnClose>(resolve("Close"));
    m_fns.isOpen      = reinterpret_cast<jlink::FnIsOpen>(resolve("IsOpen"));
    m_fns.execCommand = reinterpret_cast<jlink::FnExecCommand>(resolve("ExecCommand"));
    m_fns.tifSelect   = reinterpret_cast<jlink::FnTifSelect>(resolve("TIF_Select"));
    m_fns.connect     = reinterpret_cast<jlink::FnConnect>(resolve("Connect"));
    m_fns.rttControl  = reinterpret_cast<jlink::FnRttControl>(resolve("RTTERMINAL_Control"));
    m_fns.rttRead     = reinterpret_cast<jlink::FnRttRead>(resolve("RTTERMINAL_Read"));
    m_fns.rttWrite    = reinterpret_cast<jlink::FnRttWrite>(resolve("RTTERMINAL_Write"));

    m_fns.isConnected   = reinterpret_cast<jlink::FnIsConnected>(resolve("IsConnected"));
    m_fns.setSpeed      = reinterpret_cast<jlink::FnSetSpeed>(resolve("SetSpeed"));
    m_fns.getDllVersion = reinterpret_cast<jlink::FnGetDllVersion>(resolve("GetDLLVersion"));
    m_fns.setLogFile    = reinterpret_cast<jlink::FnSetLogFile>(resolve("SetLogFile"));
    m_fns.setErrorOut   = reinterpret_cast<jlink::FnSetErrorOut>(resolve("SetErrorOutHandler"));
    m_fns.setWarnOut    = reinterpret_cast<jlink::FnSetWarnOut>(resolve("SetWarnOutHandler"));
    m_fns.emuGetNumDev  = reinterpret_cast<jlink::FnEmuGetNumDev>(resolve("EMU_GetNumDevices"));
    m_fns.emuSelectSN   = reinterpret_cast<jlink::FnEmuSelectSN>(resolve("EMU_SelectByUSBSN"));

    m_version = m_fns.getDllVersion ? m_fns.getDllVersion() : 0;
    if (m_version && m_version < kMinVersion) {
        m_error = QStringLiteral("%1: DLL version %2 is below the tested minimum V5.00")
                      .arg(m_path, versionString());
        m_lib->unload();
        m_version = 0;
        return false;
    }
    if (m_version && m_version < kWarnVersion) {
        qCWarning(lcJlink, "%s: DLL version %s is older than V6.00; untested",
                  qPrintable(m_path), qPrintable(versionString()));
    }

    installOutputHandlers();

    m_loaded = true;
    m_error.clear();
    // Deliberately silent on success: a TUI shares fd 1 with its own escape
    // sequences (§D6), and the bound path is available as jlinkLibraryPath()
    // for a status bar that wants to show it.
    return true;
}

void JlinkApi::installOutputHandlers()
{
    if (m_fns.setErrorOut)
        m_fns.setErrorOut(&jlinkErrorOut);
    if (m_fns.setWarnOut)
        m_fns.setWarnOut(&jlinkWarnOut);
    // Belt and braces: even with both handlers installed, some builds write a
    // log file to the CWD unless one is named explicitly.
    if (m_fns.setLogFile)
        m_fns.setLogFile("/dev/null");
}

bool JlinkApi::claimSession(QString* err)
{
    if (m_sessionClaimed) {
        *err = QStringLiteral("a J-Link session is already open in this process "
                              "(libjlinkarm holds a single global connection)");
        return false;
    }
    m_sessionClaimed = true;
    return true;
}

void JlinkApi::releaseSession()
{
    m_sessionClaimed = false;
}

QString JlinkApi::versionString() const
{
    if (!m_version)
        return {};
    const int major = m_version / 10000;
    const int minor = (m_version / 100) % 100;
    const int rev   = m_version % 100;
    QString s = QStringLiteral("V%1.%2").arg(major).arg(minor, 2, 10, QLatin1Char('0'));
    if (rev > 0 && rev <= 26)
        s += QLatin1Char(static_cast<char>('a' + rev - 1));
    return s;
}
