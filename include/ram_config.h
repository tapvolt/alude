#ifndef ALUDE_RAM_CONFIG_H
#define ALUDE_RAM_CONFIG_H

#include "ram.h"

typedef enum { DISPLAY_AUTO, DISPLAY_CLI, DISPLAY_SCREEN } DisplayMode;
int display_mode(const char *name, DisplayMode *out);

#define RAM_CONFIG_MAX 1024u

typedef struct {
    const char *error; /* Static diagnostic, NULL on success. */
    unsigned line;     /* One-based physical line, zero if not applicable. */
} RamConfigResult;

/* Parse up to RAM_CONFIG_MAX raw bytes, without a terminator. NULL input
 * is valid only for length zero. Publish to non-NULL out only on success. */
RamConfigResult ram_config_parse(const uint8_t *bytes, size_t length, RamSettings *out);

RamConfigResult settings_parse(const uint8_t *bytes, size_t length, RamSettings *out,
                               DisplayMode *display);

#endif
