#include "com.h"
#include "guest_memory.h"
#include "ram_config.h"
#include <stdio.h>
#include <string.h>

static bool load_settings(RamSettings *settings)
{
    static uint8_t config[RAM_CONFIG_MAX + 1]; /* Keep the probe off the 68000 stack. */
    HostConfig file = host_read_config(config, sizeof config);
    if (!file.path) {
        *settings = ram_defaults;
        return true;
    }
    RamConfigResult result = file.size < 0
        ? (RamConfigResult){"cannot read settings", 0}
        : ram_config_parse(config, (size_t)file.size, settings);
    if (!result.error)
        return true;
    fprintf(stderr, "ALUDE: %s", file.path);
    if (result.line)
        fprintf(stderr, ":%u", result.line);
    fprintf(stderr, ": %s\n", result.error);
    return false;
}

static long read_image(const char *path, GuestMemory *memory)
{
    /* Read one extra byte to detect oversize images without seeking. */
    const size_t count = COM_MAX + 1;
    uint8_t *image;
    if (!guest_borrow_mut(memory, PSP_SEGMENT, COM_ENTRY, count, &image))
        return -1;
    return host_read(path, image, count);
}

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
    RamSettings settings;
    if (!load_settings(&settings))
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
    long size = allocation.size >= ENV_BYTES ? read_image(argv[1], &memory) : -1;
    ComResult result = {0};
    if (size >= 0)
        result = com_run(&memory, allocation.size - ENV_BYTES, (size_t)size, tail, length);
    host_ram.release(allocation);
    if (size < 0) {
        fputs("ALUDE: cannot read program\n", stderr);
        return 10;
    }
    if (result.error) {
        fprintf(stderr, "ALUDE: %s (IP=%04X, value=%02X)\n", result.error,
                (unsigned)result.ip, (unsigned)result.value);
        return 10;
    }
    return result.value;
}
