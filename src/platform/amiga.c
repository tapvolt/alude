#include "ram.h"
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/dos.h>

#ifndef __KICK13__
#error Select the Kickstart 1.3 headers and runtime with -mcrt=nix13
#endif

static HostAllocation try_alloc(RamClass memory, size_t size)
{
    if (memory != RAM_FAST && memory != RAM_ANY)
        return (HostAllocation){0};
    ULONG flags = memory == RAM_FAST ? MEMF_FAST : MEMF_ANY;
    uint8_t *bytes = AllocMem(size, flags);
    return (HostAllocation){bytes, bytes ? size : 0};
}

static void host_free(HostAllocation allocation)
{
    FreeMem(allocation.bytes, allocation.size);
}

static uint32_t total_free(void)
{
    return AvailMem(MEMF_ANY);
}

const RamAdapter host_ram = {true, total_free, try_alloc, host_free};

static long read_file(BPTR file, uint8_t *buffer, size_t capacity)
{
    if (!file)
        return -1;
    long total = 0;
    while ((size_t)total < capacity) {
        LONG n = Read(file, buffer + total, capacity - total);
        if (n <= 0) {
            if (n < 0)
                total = -1;
            break;
        }
        total += n;
    }
    Close(file);
    return total;
}

long host_read(const char *path, uint8_t *buffer, size_t capacity)
{
    return read_file(Open((STRPTR)path, MODE_OLDFILE), buffer, capacity);
}

HostConfig host_read_config(uint8_t *buffer, size_t capacity)
{
    const char *path = "S:ALUDE.cfg";
    BPTR file = Open((STRPTR)path, MODE_OLDFILE);
    if (!file && IoErr() == ERROR_OBJECT_NOT_FOUND) {
        /* Some handlers also report not-found for a directory. A lockable
         * object is present but unreadable as a file, not a default. */
        BPTR lock = Lock((STRPTR)path, ACCESS_READ);
        if (lock)
            UnLock(lock);
        else if (IoErr() == ERROR_OBJECT_NOT_FOUND)
            return (HostConfig){0};
    }
    return (HostConfig){path, read_file(file, buffer, capacity)};
}

int host_take_break(void)
{
    return (SetSignal(0, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) != 0;
}

long host_read_stdin(uint8_t *buffer, size_t capacity)
{
    BPTR input = Input();
    if (!input)
        return -1;
    return Read(input, buffer, (LONG)capacity);
}

long host_seek_stdin(int32_t delta)
{
    BPTR input = Input();
    if (!input || IsInteractive(input))
        return -1;

    /* AmigaDOS Seek returns the old position. Query before moving so that
     * neither an invalid target nor signed overflow can move the stream. */
    LONG old = Seek(input, 0, OFFSET_CURRENT);
    long target = host_seek_target(old, delta);
    if (target < 0 || !delta)
        return target;
    return Seek(input, target, OFFSET_BEGINNING) < 0 ? -1 : target;
}

int host_write(const uint8_t *buffer, size_t size)
{
    return Write(Output(), (APTR)buffer, size) == (LONG)size;
}
