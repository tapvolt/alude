#include "mapped.h"
#include "com.h"
#include "presentation.h"
#include <stdlib.h>
#include "guest_memory.h"
#include "ram_config.h"
#include <stdio.h>
#include <string.h>

/* Parsing finishes before execution. Neither phase needs a KiB of stack. */
typedef union {
    uint8_t config[RAM_CONFIG_MAX + 1];
    DosVector pairs[DOS_VECTOR_COUNT];
} Workspace;

static bool load_settings(RamSettings *settings, Workspace *work, DisplayMode *mode, DriveSettings *roots)
{
    HostConfig file = host_read_config(work->config, sizeof work->config);
    if (!file.path) {
        *settings = ram_defaults;
        return true;
    }
    RamConfigResult result = file.size < 0
        ? (RamConfigResult){"cannot read settings", 0}
        : launch_parse(work->config, (size_t)file.size, settings, mode, roots);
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

/* Decimal ASCII only. Bound both the digit count and the accumulated value. */
static int decimal(const char **text, uint32_t limit, unsigned digits, char end, uint32_t *out)
{
    const char *p = *text;
    uint32_t value = 0;
    do {
        if (!digits-- || *p < '0' || *p > '9')
            return 0;
        unsigned digit = *p++ - '0';
        if (value > (limit - digit) / 10)
            return 0;
        value = value * 10 + digit;
    } while (*p != end);
    *text = p + 1;
    *out = value;
    return 1;
}

static int parse_entry(DosEntry *entry, const char *text)
{
    int file = text[0] == 'F';
    if ((!file && text[0] != 'D') || text[1] != ':')
        return 0;
    text += 2;
    uint32_t parent;
    if (!decimal(&text, DOS_ENTRY_LIMIT, 2, ':', &parent))
        return 0;
    entry->parent = (uint8_t)parent;
    entry->attr = file ? 32 : 16;
    size_t n = 0;
    while (*text && *text != ':') {
        if (n == sizeof entry->name - 1)
            return 0;
        entry->name[n++] = *text++;
    }
    entry->name[n] = 0;
    entry->size = 0;
    if (!file)
        return !*text;
    if (*text++ != ':')
        return 0;
    return decimal(&text, UINT32_MAX, 10, 0, &entry->size);
}

static bool reserved(const char *arg)
{
    return !strncmp(arg, "--document=", 11) || !strcmp(arg, "--save-stdout") ||
           !strncmp(arg, "--display=", 10) || !strncmp(arg, "--dos=", 6) || !strcmp(arg, "--catalog") || !strcmp(arg, "--");
}

static int run_program(const char *path, const uint8_t *tail, size_t length, Workspace *work,
                       const ComConfig *config);

/* Single-task CLI. A normal DOS filter never allocates text pages. */
static Console console;
static DisplayMode mode, requested;
static int override, explicit_dos;
static HostAllocation pages;
static RamSettings display_settings;
static const char *document_path;
static int publish;

static int enough_memory(void)
{
    return !host_ram.total_free ||
           host_ram.total_free() / 1024u >= display_settings.reserve_kib;
}

static TextDisplay *acquire_display(int present)
{
    if (!console.display) {
        if (display_settings.prefer_fast && host_ram.has_fast_class)
            pages = host_ram.try_alloc(RAM_FAST, sizeof(TextDisplay));
        if (!pages.bytes)
            pages = host_ram.try_alloc(RAM_ANY, sizeof(TextDisplay));
        if (!pages.bytes || !enough_memory())
            return NULL;
        console.display = (TextDisplay *)pages.bytes;
        text_reset(console.display, 0);
    }
    if (present && !console.active && mode != DISPLAY_CLI) {
        if (screen_open()) {
            console.active = 1;
            console.dos_in = screen_interactive(0);
            console.dos_out = publish || screen_interactive(1);
            console.running = screen_live();
            if (!enough_memory())
                return NULL;
        } else if (mode == DISPLAY_SCREEN)
            return NULL;
    }
    return console.display;
}

int main(int argc, char **argv)
{
    uint8_t tail[COM_TAIL_MAX];
    size_t length = 0;
    console = (Console){.acquire = acquire_display, .refresh = screen_present, .idle = screen_idle,
                        .keyboard = {.poll = screen_poll}};
    override = explicit_dos = 0;
    mode = DISPLAY_AUTO;
    document_path = NULL;
    publish = 0;
    ComConfig config = {.console = &console};
    int program = 1;
    if (program < argc && !strncmp(argv[program], "--dos=", 6)) {
        explicit_dos = 1;
        const char *value = argv[program++] + 6;
        if (!strcmp(value, "4.00"))
            config.version = DOS_400;
        else if (strcmp(value, "3.30")) {
            fputs("ALUDE: invalid DOS version\n", stderr);
            return 10;
        }
    }
    int first = 0, count = 0;
    if (program < argc && !strncmp(argv[program], "--display=", 10)) {
        if (!display_mode(argv[program++] + 10, &requested)) {
            fputs("ALUDE: invalid display mode\n", stderr);
            return 10;
        }
        override = 1;
    }
    if (program < argc && !strncmp(argv[program], "--document=", 11)) {
        document_path = argv[program++] + 11;
        if (!*document_path) {
            fputs("ALUDE: missing document path\n", stderr);
            return 10;
        }
        if (program < argc && !strcmp(argv[program], "--save-stdout")) {
            ++program;
            if (screen_interactive(1)) {
                fputs("ALUDE: redirect --save-stdout to a fresh file\n", stderr);
                return 10;
            }
            publish = 1;
        }
    }
    if (!document_path && program < argc && !strcmp(argv[program], "--catalog")) {
        first = ++program;
        while (program < argc && strcmp(argv[program], "--"))
            ++program;
        count = program - first;
        if (!count || count > (int)DOS_ENTRY_LIMIT || program == argc) {
            fputs("ALUDE: invalid catalog\n", stderr);
            return 10;
        }
        ++program;
    } else if (program < argc && !strcmp(argv[program], "--")) {
        ++program;
    } else if (program < argc && reserved(argv[program])) {
        fputs("ALUDE: invalid option order\n", stderr);
        return 10;
    }
    if (program >= argc) {
        fputs("Usage: ALUDE program.com [arguments ...]\n", stderr);
        return 10;
    }
    for (int i = program + 1; i < argc; ++i) {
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
    int status = 10;
    HostAllocation file = {0};
    HostAllocation table = {0};
    if (document_path) {
        size_t storage = (publish ? 2u : 1u) * sizeof(Document);
        file = host_ram.try_alloc(RAM_ANY, storage);
        if (!file.bytes) {
            fputs("ALUDE: document allocation failed\n", stderr);
            goto cleanup;
        }
        Document *doc = (Document *)file.bytes;
        memset(doc,0,storage);
        doc->exists = 1;
        long bytes = host_read(document_path,doc->data,sizeof doc->data);
        if (bytes < 0 || bytes > DOCUMENT_LIMIT) {
            fputs("ALUDE: cannot read document or exceeds 16384 bytes\n",stderr);
            goto cleanup;
        }
        doc->size = (uint16_t)bytes;
        doc->writable = publish;
        console.document = doc;
    }
    DosDrive drive = {0};
    if (count) {
        table = host_ram.try_alloc(RAM_ANY, count * sizeof(DosEntry));
        if (!table.bytes) {
            fputs("ALUDE: cannot allocate catalog\n", stderr);
            goto cleanup;
        }
        DosEntry *entries = (DosEntry *)table.bytes;
        for (int i = 0; i < count; ++i)
            if (!parse_entry(&entries[i], argv[first + i])) {
                fputs("ALUDE: invalid catalog\n", stderr);
                goto cleanup;
            }
        drive = (DosDrive){entries, (size_t)count};
        if (!dos_drive_valid(&drive)) {
            fputs("ALUDE: invalid catalog\n", stderr);
            goto cleanup;
        }
        config.drive = &drive;
    }
    status = run_program(argv[program], tail, length, (Workspace *)scratch.bytes, &config);
cleanup:
    if (file.bytes)
        host_ram.release(file);
    if (table.bytes)
        host_ram.release(table);
    host_ram.release(scratch);
    return status;
}

static int run_program(const char *path, const uint8_t *tail, size_t length, Workspace *work,
                       const ComConfig *config)
{
    RamSettings settings;
    DriveSettings roots = {.current = 2};
    if (!load_settings(&settings, work, &mode, &roots))
        return 10;
    ComConfig launch = *config;
    if (!explicit_dos)
        launch.version = roots.version;
    config = &launch;
    HostAllocation mounts = {0};
    if (roots.count && !launch.drive) {
        if (document_path) {
            fputs("ALUDE: cannot combine mapped drives with a document\n", stderr);
            return 10;
        }
        mounts = host_ram.try_alloc(RAM_ANY, sizeof(MappedDrives));
        if (!mounts.bytes) {
            fputs("ALUDE: cannot reserve mapped directory workspace\n", stderr);
            return 10;
        }
        launch.mapped = (MappedDrives *)mounts.bytes;
        mapped_init(launch.mapped, &roots);
        launch.mapped->scan = host_directory;
    }
    if (override)
        mode = requested;
    display_settings = settings;
    const HostAllocation allocation = ram_acquire(settings, &host_ram);
    if (!allocation.bytes) {
        if (mounts.bytes) host_ram.release(mounts);
        fputs("ALUDE: cannot allocate guest RAM; free memory or check MinRAM and SystemReserve\n", stderr);
        return 10;
    }
    memset(allocation.bytes, 0, allocation.size);
    GuestMemory memory = {
        .bytes = allocation.bytes, .capacity = allocation.size,
        .console = config->console, .base = ENV_SEGMENT * 16ul, .length = allocation.size
    };
    long size = allocation.size >= ENV_BYTES ? read_image(path, &memory, allocation.size - ENV_BYTES) : -1;
    ComResult result = {0};
#ifdef ALUDE_AMIGA_BREAK
    int (*take_break)(void) = host_take_break;
#else
    int (*take_break)(void) = NULL;
#endif
    if (size >= 0 && publish && !acquire_display(0))
        result.error = "cannot reserve document console";
    else if (size >= 0 && mode == DISPLAY_SCREEN && !acquire_display(1))
        result.error = "screen unavailable or insufficient system reserve";
    else if (size >= 0) {
        if (publish)
            console.dos_out = 1;
        result = com_run_configured(&memory, allocation.size - ENV_BYTES, (size_t)size, tail, length,
                                    work->pairs, take_break, config);
    }
    if (size >= 0 && !result.error && !result.interrupted && !result.value && publish) {
        Document *doc = console.document;
        if (!doc->exists || !doc->saved || doc->dirty)
            result.error = "document was not saved and closed";
        else if (doc->size && !host_write(doc->data,doc->size))
            result.error = "cannot export edited document";
    }
    if (console.active) {
        screen_present(console.display, 1);
        screen_close();
    }
    if (pages.bytes)
        host_ram.release(pages);
    pages = (HostAllocation){0};
    console.display = NULL;
    host_ram.release(allocation);
    if (mounts.bytes) host_ram.release(mounts);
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
