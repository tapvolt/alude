#ifndef ALUDE_HOST_H
#define ALUDE_HOST_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint8_t *bytes;
    size_t size;
} HostAllocation;

typedef struct {
    const char *path; /* NULL if missing or skipped; otherwise valid until next lookup. */
    long size;        /* Raw bytes read, or -1 on error. */
} HostConfig;

/* Read only the platform's optional settings file, up to capacity bytes. */
HostConfig host_read_config(uint8_t *buffer, size_t capacity);
/* Read up to capacity bytes; -1 on failure. Only the CLI supplies paths. */
long host_read(const char *path, uint8_t *buffer, size_t capacity);
/* Amiga CLI only. Consume the calling task's Ctrl+C bit, preserving other signals. */
int host_take_break(void);
/* One synchronous stdin transfer (1..65535 bytes requested). Return the
 * actual count, 0 at EOF or -1 on failure. Never retain the buffer. */
long host_read_stdin(uint8_t *buffer, size_t capacity);
/* Signed relative move on the existing input stream. Return the new
 * absolute position in 0..INT32_MAX, or -1 on rejection or failure. */
long host_seek_stdin(int32_t delta);

/* Check before addition even on a 32-bit host. */
static inline long host_seek_target(long position, int32_t delta)
{
    if (position < 0 || position > INT32_MAX ||
        delta < -position || delta > INT32_MAX - position)
        return -1;
    return position + delta;
}

/* Return nonzero only if the complete byte range was written. */
int host_write(const uint8_t *buffer, size_t size);

#endif
