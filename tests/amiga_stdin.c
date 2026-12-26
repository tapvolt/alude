#include "host.h"
#include <assert.h>
#include <proto/dos.h>

/* Substitute only the AmigaDOS calls, not host_read_stdin. */
static ULONG signals;

ULONG record_signal(ULONG bits, ULONG mask)
{
    assert(!bits && mask == SIGBREAKF_CTRL_C);
    ULONG old = signals;
    signals &= ~mask;
    return old;
}

static uint8_t buffer[5];
static BPTR handle;
static LONG reply;
static unsigned inputs, reads;

BPTR record_input(void)
{
    ++inputs;
    return handle;
}

LONG record_read(BPTR file, APTR destination, LONG length)
{
    assert(handle && file == handle);
    assert(destination == buffer + 1 && length == 4);
    ++reads;
    return reply;
}

static LONG position, destination, console;
static unsigned seeks;

LONG record_interactive(BPTR file)
{
    assert(handle && file == handle);
    return console;
}

LONG record_seek(BPTR file, LONG offset, LONG origin)
{
    assert(handle && file == handle);
    ++seeks;
    if (origin == OFFSET_CURRENT) {
        assert(offset == 0);
        return position;
    }
    assert(origin == OFFSET_BEGINNING && offset == destination);
    return reply;
}

int main(void)
{
    signals = SIGBREAKF_CTRL_C | SIGBREAKF_CTRL_D;
    assert(host_take_break());
    assert(!host_take_break() && signals == SIGBREAKF_CTRL_D);
    assert(host_read_stdin(buffer + 1, 4) == -1);
    assert(inputs == 1 && reads == 0);

    /* Return short reads immediately. Don't narrow failures or impossible counts. */
    static const LONG results[] = {3, 0, -1, 65536};
    for (unsigned i = 0; i < sizeof results / sizeof results[0]; ++i) {
        handle = 42 + i;
        reply = results[i];
        assert(host_read_stdin(buffer + 1, 4) == reply);
        assert(inputs == i + 2 && reads == i + 1);
    }
    handle = 0;
    assert(host_seek_stdin(-1) == -1 && !seeks);
    handle = 5;
    console = 1;
    assert(host_seek_stdin(0) == -1 && !seeks);
    console = 0;
    position = 4096;
    destination = 4094;
    reply = position;
    assert(host_seek_stdin(-2) == 4094 && seeks == 2);
    assert(host_seek_stdin(0) == 4096 && seeks == 3);
    assert(host_seek_stdin(-4097) == -1 && seeks == 4);
    assert(host_seek_stdin(INT32_MIN) == -1 && seeks == 5);
    assert(host_seek_stdin(INT32_MAX) == -1 && seeks == 6);
    reply = -1;
    assert(host_seek_stdin(-2) == -1 && seeks == 8);
    position = -1;
    assert(host_seek_stdin(1) == -1 && seeks == 9);
    return 0;
}
