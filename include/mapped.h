#ifndef ALUDE_MAPPED_H
#define ALUDE_MAPPED_H

#include "ram_config.h"

/* All native state stays in CLI-owned storage outside the guest. Only the
 * selected directory has a buffer. Recursion consumes no additional stack. */
enum { MAP_PATH = 64, MAP_SIBLINGS = 256, MAP_SEARCHES = 40 };
typedef struct {
    char name[13];
    uint8_t attr;
    uint32_t size;
} MappedEntry;

typedef struct {
    MappedEntry items[MAP_SIBLINGS];
    unsigned count;
    uint32_t identity;
    char match[13]; /* Actual enumerated leaf, never a guest operand. */
} HostListing;

typedef struct {
    char path[MAP_PATH];
    uint32_t serial, stamp;
    unsigned drive, finished;
} MappedSearch;

typedef struct MappedDrives {
    char storage[RAM_CONFIG_MAX + 1];
    const char *roots[DRIVE_COUNT];
    unsigned current, span;
    char cwd[DRIVE_COUNT][MAP_PATH];
    MappedSearch searches[MAP_SEARCHES];
    uint32_t sequence;
    HostListing list;
    unsigned (*scan)(const char *root, const char *path, HostListing *list);
} MappedDrives;

void mapped_init(MappedDrives *map, const DriveSettings *settings);
int mapped_service(MappedDrives *map, Cpu *cpu, GuestMemory *mem, DosDta dta, unsigned fn,
                   const char **fault);

/* Native metadata adapters return DOS errors, zero for a complete directory. */
unsigned host_directory(const char *root, const char *path, HostListing *list);
unsigned mapped_add(HostListing *list, const char *wanted, const char *actual,
                    int directory, uint32_t size, unsigned readonly);
#endif
