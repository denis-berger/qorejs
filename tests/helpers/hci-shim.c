// LD_PRELOAD: a Bluetooth adapter behind a socketpair, for LePhy
// (tests/test-bluetooth-crash.sh, tests/test-bluetooth-binding.sh). AA:BB:CC:DD:EE:01 to
// :09 are linked, with handles 1 to 9. It answers LE Read PHY (1M) and LE Set PHY (accepted, then an
// update to 2M). HCI_MODE, any of: "event-first" an update of link 1 before the answer to a read,
// "refuse-2" refuses the second Set PHY, "silent" sends no update, "gone" drops the
// adapter at the first Set PHY.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

static int ours = -1, adapter = -1, sets;

static int mode(const char* name)
{
    const char* m = getenv("HCI_MODE");
    return m && strstr(m, name) != NULL;
}

int socket(int domain, int type, int protocol)
{
    int (*real)(int, int, int) = dlsym(RTLD_NEXT, "socket");
    if (domain != 31)
        return real(domain, type, protocol);
    int s[2];
    if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0, s) < 0)
        return -1;
    ours = s[0];
    adapter = s[1];
    return ours;
}

int bind(int fd, const struct sockaddr* a, socklen_t n)
{
    int (*real)(int, const struct sockaddr*, socklen_t) = dlsym(RTLD_NEXT, "bind");
    return fd == ours ? 0 : real(fd, a, n);
}

int setsockopt(int fd, int level, int opt, const void* v, socklen_t n)
{
    int (*real)(int, int, int, const void*, socklen_t) = dlsym(RTLD_NEXT, "setsockopt");
    return fd == ours ? 0 : real(fd, level, opt, v, n);
}

int ioctl(int fd, unsigned long request, ...)
{
    int (*real)(int, unsigned long, ...) = dlsym(RTLD_NEXT, "ioctl");
    va_list args;
    va_start(args, request);
    unsigned char* p = va_arg(args, void*);
    va_end(args);
    if (fd != ours)
        return real(fd, request, p);
    if ((request & 0xff) == 212) {      // hci_conn_list_req: dev, count, then the links
        for (int h = 1; h <= 9; h++) {
            unsigned char* c = p + 4 + (h - 1) * 16;
            const unsigned char link[] = { h, 0, h, 0xee, 0xdd, 0xcc, 0xbb, 0xaa, 0x80 };
            memcpy(c, link, sizeof link);
        }
        p[2] = 9;
        return 0;
    }
    p[8] = p[0];                        // hci_conn_info_req: bdaddr first, handle at 8
    p[9] = 0;
    return 0;
}

static void event(const unsigned char* e, size_t n)
{
    if (send(adapter, e, n, 0) < 0)
        perror("hci-shim");
}

ssize_t write(int fd, const void* v, size_t n)
{
    ssize_t (*real)(int, const void*, size_t) = dlsym(RTLD_NEXT, "write");
    if (fd < 0 || fd != ours)
        return real(fd, v, n);
    const unsigned char* c = v;
    const int op = c[1] | c[2] << 8;
    if (op == 0x2030) {
        const unsigned char update[] = { 4, 0x3e, 6, 0x0c, 0, 1, 0, 2, 2 };
        const unsigned char done[] = { 4, 0x0e, 8, 1, 0x30, 0x20, 0, c[4], 0, 1, 1 };
        if (mode("event-first"))
            event(update, sizeof update);
        event(done, sizeof done);
    } else if (op == 0x2032) {
        const int refused = ++sets == 2 && mode("refuse-2");
        const unsigned char status[] = { 4, 0x0f, 4, refused ? 0x0c : 0, 1, 0x32, 0x20 };
        const unsigned char update[] = { 4, 0x3e, 6, 0x0c, 0, c[4], 0, 2, 2 };
        if (mode("gone")) {
            close(adapter);
            return (ssize_t)n;
        }
        event(status, sizeof status);
        if (!refused && !mode("silent"))
            event(update, sizeof update);
    }
    return (ssize_t)n;
}
