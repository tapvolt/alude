#define _POSIX_C_SOURCE 200809L
#include "ram.h"
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

static HostAllocation try_alloc(RamClass memory, size_t size)
{
    if (memory != RAM_ANY)
        return (HostAllocation){0};
    uint8_t *bytes = malloc(size);
    return (HostAllocation){bytes, bytes ? size : 0};
}

static void host_free(HostAllocation allocation)
{
    free(allocation.bytes);
}

const RamAdapter host_ram = {false, NULL, try_alloc, host_free};

static long read_file(FILE *file, uint8_t *buffer, size_t capacity)
{
    if (!file)
        return -1;
    size_t size = fread(buffer, 1, capacity, file);
    int failed = ferror(file);
    if (fclose(file) || failed)
        return -1;
    return (long)size;
}

long host_read(const char *path, uint8_t *buffer, size_t capacity)
{
    return read_file(fopen(path, "rb"), buffer, capacity);
}

HostConfig host_read_config(uint8_t *buffer, size_t capacity)
{
    static char path[PATH_MAX];
    const char *home = getenv("HOME");
    if (!home || home[0] != '/')
        return (HostConfig){0};
    int n = snprintf(path, sizeof path, "%s/.config/alude/ALUDE.cfg", home);
    if (n < 0 || (size_t)n >= sizeof path)
        return (HostConfig){"$HOME/.config/alude/ALUDE.cfg", -1};
    FILE *file = fopen(path, "rb");
    if (!file && errno == ENOENT)
        return (HostConfig){0};
    return (HostConfig){path, read_file(file, buffer, capacity)};
}

long host_read_stdin(uint8_t *buffer, size_t capacity)
{
    ssize_t count;
    do {
        count = read(STDIN_FILENO, buffer, capacity);
    } while (count < 0 && errno == EINTR);
    return count;
}

long host_seek_stdin(int32_t delta)
{
    struct stat info;
    if (fstat(STDIN_FILENO, &info) || !S_ISREG(info.st_mode))
        return -1;
    off_t old = lseek(STDIN_FILENO, 0, SEEK_CUR);
    if (old < 0 || old > INT32_MAX)
        return -1;
    long target = host_seek_target((long)old, delta);
    if (target < 0 || !delta)
        return target;
    return lseek(STDIN_FILENO, target, SEEK_SET) == target ? target : -1;
}

int host_write(const uint8_t *buffer, size_t size)
{
    return fwrite(buffer, 1, size, stdout) == size && fflush(stdout) == 0;
}
