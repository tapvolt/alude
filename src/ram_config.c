#include "ram_config.h"
#include <string.h>

static bool matches(const uint8_t *start, const uint8_t *end, const char *text)
{
    size_t length = (size_t)(end - start);
    return length == strlen(text) && !memcmp(start, text, length);
}

static const char *decimal(const uint8_t *start, const uint8_t *end, uint32_t *out)
{
    uint32_t value = 0;
    for (const uint8_t *p = start; p < end; ++p) {
        if (*p < '0' || *p > '9')
            return "expected unsigned decimal KiB";
        unsigned digit = *p - '0';
        if (value > UINT32_MAX / 10 || (value == UINT32_MAX / 10 && digit > UINT32_MAX % 10))
            return "decimal value exceeds 32 bits";
        value = value * 10 + digit;
    }
    *out = value;
    return NULL;
}

static bool space(uint8_t byte)
{
    return byte == ' ' || byte == '\t';
}

enum { MIN_RAM, MAX_RAM, PREFER_FAST, RESERVE, DISPLAY, VERSION, DEFAULT_DRIVE, KEY_COUNT };

enum Section { LEGACY, GENERAL, MEMORY, DRIVES, SECTION_COUNT };

static int letter(uint8_t ch)
{
    if (ch >= 'a' && ch <= 'z') ch -= 32;
    return ch >= 'A' && ch <= 'Z' ? ch - 'A' : -1;
}

/* Syntax is checked on every platform, including for unused mappings.
 * Root lookup and operating system checks happen later, never here. */
static int absolute_root(const uint8_t *p, const uint8_t *end)
{
    if (end - p > HOST_ROOT_LIMIT)
        return 0;
    if (*p == '/') {
        if (++p == end) return 1;
    } else {
        const uint8_t *colon = memchr(p, ':', end - p);
        if (!colon || colon == p || colon - p > 30 || letter(*p) < 0)
            return 0;
        while (p < colon) {
            if (letter(*p) < 0 && (*p < '0' || *p > '9') && *p != '_' && *p != '-')
                return 0;
            ++p;
        }
        if (++p == end) return 1;
    }
    for (;;) {
        const uint8_t *part = p;
        while (p < end && *p != '/') {
            if (*p <= ' ' || strchr(":;#=\\*?\"|<>", *p))
                return 0;
            ++p;
        }
        if (part == p || matches(part,p,".") || matches(part,p,".."))
            return 0;
        if (p == end) return 1;
        ++p;
    }
}

typedef struct {
    enum Section section;
    unsigned seen;
    unsigned lines[KEY_COUNT];
    DriveSettings drives;
} Parser;

static const char *parse_line(const uint8_t *start, const uint8_t *end, RamSettings *settings,
                              DisplayMode *mode, unsigned line, Parser *parser)
{
    static const char *const names[KEY_COUNT] = {
        [MIN_RAM] = "MinRAM", [MAX_RAM] = "MaxRAM",
        [PREFER_FAST] = "PreferFastRAM", [RESERVE] = "SystemReserve", [DISPLAY] = "Display",
        [VERSION] = "DOSVersion", [DEFAULT_DRIVE] = "DefaultDrive"
    };
    while (start < end && space(*start))
        ++start;
    if (start == end || *start == '#' || *start == ';')
        return NULL;
    if (*start == '[') {
        static const char *const sections[] = {"", "[General]", "[Memory]", "[Drives]"};
        while (end > start && space(end[-1])) --end;
        for (unsigned i = GENERAL; i < SECTION_COUNT; i++) {
            if (!matches(start,end,sections[i])) continue;
            if (parser->seen & (1u << i)) return "duplicate section";
            parser->seen |= 1u << i;
            parser->section = (enum Section)i;
            return NULL;
        }
        return "invalid settings section";
    }
    const uint8_t *equal = memchr(start, '=', end - start);
    if (!equal || equal == start)
        return "expected key=value";
    const uint8_t *value = equal + 1;
    while (equal > start && space(equal[-1]))
        --equal;
    while (value < end && space(*value))
        ++value;
    while (end > value && space(end[-1]))
        --end;
    if (value == end || memchr(value, '=', end - value))
        return "expected key=value";

    DriveSettings *drives = &parser->drives;
    if (parser->section == DRIVES) {
        if (equal - start != 2 || start[1] != ':' || letter(*start) < 0)
            return "expected drive letter and colon";
        unsigned drive = letter(*start);
        if (drives->root[drive]) return "duplicate drive mapping";
        if (!absolute_root(value,end)) return "invalid or excessive drive root";
        drives->root[drive] = value;
        drives->length[drive] = (uint8_t)(end - value);
        ++drives->count;
        return NULL;
    }

    unsigned key = 0;
    while (key < KEY_COUNT && !matches(start, equal, names[key]))
        ++key;
    if (key == KEY_COUNT)
        return "unknown RAM setting";
    if ((key >= VERSION && parser->section != GENERAL) ||
        (key < VERSION && key != DISPLAY && parser->section == GENERAL))
        return "setting in wrong section";
    if (parser->lines[key])
        return key >= VERSION ? "duplicate general setting" : "duplicate RAM setting";
    parser->lines[key] = line;
    if (key == VERSION) {
        if (matches(value,end,"4.00")) drives->version = DOS_400;
        else if (!matches(value,end,"3.30")) return "DOSVersion must be 3.30 or 4.00";
        return NULL;
    }
    if (key == DEFAULT_DRIVE) {
        if (end-value != 2 || value[1] != ':' || letter(*value) < 0)
            return "DefaultDrive must be A: through Z:";
        drives->current = letter(*value);
        return NULL;
    }

    if (key == DISPLAY) {
        if (matches(value,end,"Auto"))
            *mode = DISPLAY_AUTO;
        else if (matches(value,end,"CLI"))
            *mode = DISPLAY_CLI;
        else if (matches(value,end,"Screen"))
            *mode = DISPLAY_SCREEN;
        else
            return "Display must be Auto, CLI or Screen";
        return NULL;
    }
    if (key == MIN_RAM)
        return decimal(value, end, &settings->min_kib);
    if (key == MAX_RAM)
        return decimal(value, end, &settings->max_kib);
    if (key == RESERVE)
        return decimal(value, end, &settings->reserve_kib);
    if (matches(value, end, "Yes"))
        settings->prefer_fast = true;
    else if (matches(value, end, "No"))
        settings->prefer_fast = false;
    else
        return "PreferFastRAM must be Yes or No";
    return NULL;
}

RamConfigResult launch_parse(const uint8_t *bytes, size_t length, RamSettings *out,
                               DisplayMode *display, DriveSettings *drives)
{
    if (length > RAM_CONFIG_MAX)
        return (RamConfigResult){"settings exceed 1024 bytes", 0};
    if (!out || (!bytes && length))
        return (RamConfigResult){"invalid settings buffer", 0};
    RamSettings settings = ram_defaults;
    DisplayMode mode = DISPLAY_AUTO;
    Parser parser = {.drives.current = 2};
    const unsigned *lines = parser.lines;
    unsigned line = 1;
    size_t pos = 0;
    while (pos < length) {
        size_t start = pos;
        while (pos < length && bytes[pos] != '\n') {
            uint8_t byte = bytes[pos];
            if (byte == '\r' && pos + 1 < length && bytes[pos + 1] == '\n')
                break;
            if (byte != '\t' && (byte < ' ' || byte > '~'))
                return (RamConfigResult){"expected printable ASCII, tab, LF or CRLF", line};
            ++pos;
        }
        const char *error = parse_line(bytes + start, bytes + pos, &settings, &mode, line, &parser);
        if (error)
            return (RamConfigResult){error, line};
        if (pos < length)
            pos += bytes[pos] == '\r' ? 2 : 1;
        ++line;
    }

    switch (ram_validate(settings)) {
    case RAM_INVALID_MIN:
        return (RamConfigResult){"MinRAM must be 72 to 640 KiB", lines[MIN_RAM]};
    case RAM_INVALID_MAX:
        return (RamConfigResult){"MaxRAM must be 72 to 640 KiB", lines[MAX_RAM]};
    case RAM_REVERSED_BOUNDS:
        return (RamConfigResult){"MinRAM exceeds MaxRAM",
                                 lines[MIN_RAM] > lines[MAX_RAM] ? lines[MIN_RAM] : lines[MAX_RAM]};
    case RAM_INVALID_RESERVE:
        return (RamConfigResult){"SystemReserve exceeds byte count limit", lines[RESERVE]};
    case RAM_VALID:
        break;
    }
    if (parser.drives.count && !parser.drives.root[parser.drives.current])
        return (RamConfigResult){"default drive has no mapping", lines[DEFAULT_DRIVE]};
    if (drives) *drives = parser.drives;
    *out = settings;
    if (display)
        *display = mode;
    return (RamConfigResult){0};
}

RamConfigResult settings_parse(const uint8_t *bytes, size_t length, RamSettings *out,
                               DisplayMode *display)
{
    return launch_parse(bytes, length, out, display, NULL);
}

RamConfigResult ram_config_parse(const uint8_t *bytes, size_t length, RamSettings *out)
{
    return settings_parse(bytes,length,out,NULL);
}

int display_mode(const char *value, DisplayMode *out)
{
    if (!strcmp(value,"auto"))
        *out = DISPLAY_AUTO;
    else if (!strcmp(value,"cli"))
        *out = DISPLAY_CLI;
    else if (!strcmp(value,"screen"))
        *out = DISPLAY_SCREEN;
    else
        return 0;
    return 1;
}
