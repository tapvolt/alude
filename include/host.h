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
/* One synchronous stdin transfer (1..65535 bytes requested). Return the
 * actual count, 0 at EOF or -1 on failure. Never retain the buffer. */
long host_read_stdin(uint8_t *buffer, size_t capacity);
/* Return nonzero only if the complete byte range was written. */
int host_write(const uint8_t *buffer, size_t size);

#endif
