// A stand-in for SEGGER's libjlinkarm.so (tests/test-bluetooth-crash.sh), named by
// QOREJS_JLINK_LIB. STUB_LOG: every call, one line each. STUB_HELLO: channel 0 has
// "hello\n" for the first reads. STUB_ROOM=n: the target takes n bytes per write and
// drains them between two reads. Channel 5 always fails; the only probe is number 123.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int is_open, reads, room = -1;

static FILE* out(void)
{
    static FILE* f;
    if (!f) {
        f = fopen(getenv("STUB_LOG") ? getenv("STUB_LOG") : "/dev/null", "w");
        setvbuf(f, NULL, _IOLBF, 0);
    }
    return f;
}

const char* JLINK_OpenEx(void* log, void* err)
{
    (void)log; (void)err;
    is_open = 1;
    fprintf(out(), "open\n");
    return NULL;
}
void JLINK_Close(void) { is_open = 0; fprintf(out(), "close\n"); }
int JLINK_IsOpen(void) { return is_open; }
int JLINK_ExecCommand(const char* cmd, char* err, int n)
{
    (void)err; (void)n;
    fprintf(out(), "exec %s\n", cmd);
    return 0;
}
int JLINK_TIF_Select(int i) { fprintf(out(), "interface %d\n", i); return 0; }
int JLINK_Connect(void) { return 0; }
void JLINK_SetSpeed(unsigned khz) { fprintf(out(), "speed %u\n", khz); }
int JLINK_GetDLLVersion(void) { return 92401; }
int JLINK_EMU_SelectByUSBSN(unsigned sn)
{
    fprintf(out(), "select %u\n", sn);
    return sn == 123 ? 0 : -1;
}
int JLINK_RTTERMINAL_Control(unsigned cmd, void* p) { (void)cmd; (void)p; return 0; }

int JLINK_RTTERMINAL_Read(unsigned ch, char* buf, unsigned n)
{
    (void)n;
    if (ch > 1000) {                       // read from a list that is gone
        printf("read of channel %u\n", ch);
        fflush(stdout);
        _Exit(9);
    }
    if (ch == 0) {
        fprintf(out(), "tick\n");
        if (getenv("STUB_ROOM")) room = atoi(getenv("STUB_ROOM"));
        if (getenv("STUB_HELLO") && reads++ < 3) {
            memcpy(buf, "hello\n", 6);
            return 6;
        }
    }
    return ch == 5 ? -1 : 0;
}

int JLINK_RTTERMINAL_Write(unsigned ch, const char* buf, unsigned n)
{
    if (room >= 0) {
        if (n > (unsigned)room) n = (unsigned)room;
        room -= (int)n;
    }
    fprintf(out(), "write %u [%.*s]\n", ch, (int)n, buf);
    return (int)n;
}
