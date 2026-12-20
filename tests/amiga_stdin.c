#include "host.h"
#include <assert.h>
#include <proto/dos.h>

/* Substitute only the AmigaDOS calls, not host_read_stdin. */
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

int main(void)
{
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
    return 0;
}
