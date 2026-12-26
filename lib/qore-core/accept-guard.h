#pragma once

#include <QTcpServer>
#include <QTimer>

#include <sys/resource.h>
#include <unistd.h>

#include <utility>

// Keeps a listening server from taking the last files of its process. Qt does not
// notice when accept() finds no free one: the socket stays readable, and the event
// loop spins with a whole CPU core. And without a spare file the process cannot serve
// the connections it has either.
//
// A connection that would take one of the last files is closed, and the server rests
// until there are more. Header-only: libqore-core does not link Qt Network.
class AcceptGuard {
public:
    explicit AcceptGuard(QTcpServer* server) : m_server(server)
    {
        m_rest.setInterval(1000);
        QObject::connect(&m_rest, &QTimer::timeout, server, [this] { tryAgain(); });
    }

    // For incomingConnection(). A new file always gets the lowest free number.
    static bool isScarce(qintptr descriptor)
    {
        rlimit limit;
        if (getrlimit(RLIMIT_NOFILE, &limit) != 0 || limit.rlim_cur == RLIM_INFINITY)
            return false;
        const rlim_t spare = qMin<rlim_t>(16, limit.rlim_cur / 4);
        return rlim_t(descriptor) >= limit.rlim_cur - spare;
    }

    void refuse(qintptr descriptor)
    {
        ::close(int(descriptor));
        // Once: a peer that wants to could go on like that.
        if (!std::exchange(m_told, true))
            qWarning("Too many open files (see `ulimit -n`): port %d takes no connection for now",
                     m_server->serverPort());
        m_server->pauseAccepting();
        m_rest.start();
    }

private:
    void tryAgain()
    {
        const int probe = m_server->isListening() ? ::dup(int(m_server->socketDescriptor())) : 0;
        if (probe > 0)
            ::close(probe);
        if (probe < 0 || isScarce(probe))
            return;
        m_rest.stop();
        if (m_server->isListening())
            m_server->resumeAccepting();
    }

    QTcpServer* m_server;
    QTimer      m_rest;
    bool        m_told = false;
};
