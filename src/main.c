#include "com.h"
#include "guest_memory.h"
#include "ram_config.h"
#include <stdio.h>
#include <string.h>

/* Parsing finishes before execution. Neither phase needs a KiB of stack. */
typedef union {
    uint8_t config[RAM_CONFIG_MAX + 1];
    DosVector pairs[DOS_VECTOR_COUNT];
} Workspace;

static bool load_settings(RamSettings *settings, Workspace *work)
{
    HostConfig file = host_read_config(work->config, sizeof work->config);
    if (!file.path) {
        *settings = ram_defaults;
        return true;
    }
    RamConfigResult result = file.size < 0
        ? (RamConfigResult){"cannot read settings", 0}
        : ram_config_parse(work->config, (size_t)file.size, settings);
    if (!result.error)
        return true;
    fprintf(stderr, "ALUDE: %s", file.path);
    if (result.line)
        fprintf(stderr, ":%u", result.line);
    fprintf(stderr, ": %s\n", result.error);
    return false;
}

static long read_image(const char *path, GuestMemory *memory, size_t program_bytes)
{
    /* Read one extra byte to detect oversize images without seeking. */
    uint8_t *image;
    size_t count = com_stage(memory, program_bytes, &image);
    if (!count)
        return -1;
    return host_read(path, image, count);
}

static int run_program(const char *path, const uint8_t *tail, size_t length, Workspace *work);

int main(int argc, char **argv)
{
    uint8_t tail[COM_TAIL_MAX];
    size_t length = 0;
    if (argc < 2) {
        fputs("Usage: ALUDE program.com [arguments ...]\n", stderr);
        return 10;
    }
    for (int i = 2; i < argc; ++i) {
        size_t n = strlen(argv[i]);
        if (n >= sizeof tail - length) { /* also need one leading space */
            fputs("ALUDE: command tail exceeds 126 bytes\n", stderr);
            return 10;
        }
        if (strpbrk(argv[i], "\r\n")) {
            fputs("ALUDE: command tail contains CR or LF\n", stderr);
            return 10;
        }
        tail[length++] = ' ';
        memcpy(tail + length, argv[i], n);
        length += n;
    }
    /* Settings are not known yet. Hold this block through ram_acquire so
     * the guest reserve checks already account for it. */
    HostAllocation scratch = host_ram.try_alloc(RAM_ANY, sizeof(Workspace));
    if (!scratch.bytes) {
        fputs("ALUDE: cannot allocate startup workspace\n", stderr);
        return 10;
    }
    int status = run_program(argv[1], tail, length, (Workspace *)scratch.bytes);
    host_ram.release(scratch);
    return status;
}

static int run_program(const char *path, const uint8_t *tail, size_t length, Workspace *work)
{
    RamSettings settings;
    if (!load_settings(&settings, work))
        return 10;
    const HostAllocation allocation = ram_acquire(settings, &host_ram);
    if (!allocation.bytes) {
        fputs("ALUDE: cannot allocate guest RAM; free memory or check MinRAM and SystemReserve\n", stderr);
        return 10;
    }
    memset(allocation.bytes, 0, allocation.size);
    GuestMemory memory = {
        .bytes = allocation.bytes, .capacity = allocation.size,
        .base = ENV_SEGMENT * 16ul, .length = allocation.size
    };
    long size = allocation.size >= ENV_BYTES ? read_image(path, &memory, allocation.size - ENV_BYTES) : -1;
    ComResult result = {0};
#ifdef ALUDE_AMIGA_BREAK
    int (*take_break)(void) = host_take_break;
#else
    int (*take_break)(void) = NULL;
#endif
    if (size >= 0)
        result = com_run(&memory, allocation.size - ENV_BYTES, (size_t)size, tail, length,
                         work->pairs, take_break);
    host_ram.release(allocation);
    if (size < 0) {
        fputs("ALUDE: cannot read program\n", stderr);
        return 10;
    }
    if (result.interrupted) {
        fputs("ALUDE: Execution interrupted\n", stderr);
        return 10;
    }
    if (result.error) {
        fprintf(stderr, "ALUDE: %s (IP=%04X, value=%02X)\n", result.error,
                (unsigned)result.ip, (unsigned)result.value);
        return 10;
    }
    return result.value;
}
