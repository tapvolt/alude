#ifndef ALUDE_RAM_CONFIG_H
#define ALUDE_RAM_CONFIG_H

#include "ram.h"
#include "com.h"

typedef enum { DISPLAY_AUTO, DISPLAY_CLI, DISPLAY_SCREEN } DisplayMode;
int display_mode(const char *name, DisplayMode *out);

#define RAM_CONFIG_MAX 1024u

typedef struct {
    const char *error; /* Static diagnostic, NULL on success. */
    unsigned line;     /* One-based physical line, zero if not applicable. */
} RamConfigResult;

/* Borrowed spans into the original bytes, never implicitly NUL-terminated. */
enum { DRIVE_COUNT = 26, HOST_ROOT_LIMIT = 255 };
typedef struct {
    const uint8_t *root[DRIVE_COUNT];
    uint8_t length[DRIVE_COUNT];
    unsigned current, count;
    DosVersion version;
} DriveSettings;

RamConfigResult launch_parse(const uint8_t *bytes, size_t length, RamSettings *out,
                             DisplayMode *display, DriveSettings *drives);

/* Parse up to RAM_CONFIG_MAX raw bytes, without a terminator. NULL input
 * is valid only for length zero. Publish to non-NULL out only on success. */
RamConfigResult ram_config_parse(const uint8_t *bytes, size_t length, RamSettings *out);

RamConfigResult settings_parse(const uint8_t *bytes, size_t length, RamSettings *out,
                               DisplayMode *display);

#endif
