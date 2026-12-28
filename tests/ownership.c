#include "com.h"
#include "ram.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>

/* Link the real CLI entry point and COM runtime with a recording host. */
int alude_main(int argc, char **argv);

static uint8_t storage[1 + 647184 + 1];
static uint8_t *const backing = storage + 1;
static size_t available, acquired;
static uint8_t *scratch, *catalog;
static bool fail_catalog;
static bool short_block;
static const char *document;
static long document_size;
static const char *image; /* NUL-free test images; NULL simulates read failure. */
static const char *expected; /* Scratch (S/s), Config, Alloc, Read, Input, Write and Free. */

static unsigned break_after;
static bool break_during_read;

int host_take_break(void)
{
    return break_after && !--break_after;
}

static void expect(char call)
{
    assert(*expected == call);
    ++expected;
}

HostConfig host_read_config(uint8_t *buffer, size_t capacity)
{
    expect('C');
    assert(buffer == scratch && capacity == 1025);
    if (!document && !document_size)
        return (HostConfig){0};
    if (document_size > 0) {
        assert((size_t)document_size <= capacity);
        memcpy(buffer, document, (size_t)document_size);
    }
    return (HostConfig){"test.cfg", document_size};
}

static HostAllocation try_alloc(RamClass memory, size_t size)
{
    assert(!acquired && memory == RAM_ANY && size <= sizeof storage - 2);
    if (!scratch) {
        expect('S');
        assert(size == 1026); /* 1025-byte config probe, word aligned */
        if (size > available)
            return (HostAllocation){0};
        scratch = malloc(size);
        assert(scratch);
        return (HostAllocation){scratch, size};
    }
    if (size == sizeof(DosEntry)) {
        expect('T');
        assert(!catalog);
        if (fail_catalog || size > available)
            return (HostAllocation){0};
        catalog = malloc(size);
        assert(catalog);
        return (HostAllocation){catalog, size};
    }
    expect('A');
    if (size > available)
        return (HostAllocation){0};
    /* Deliberately short adapter result only for the failed-borrow check. */
    acquired = short_block ? 65550 : size;
    memset(storage, 0xa5, sizeof storage);
    return (HostAllocation){backing, acquired};
}

static void release(HostAllocation allocation)
{
    if (allocation.bytes == catalog) {
        expect('t');
        assert(catalog && !acquired && scratch && allocation.size == sizeof(DosEntry));
        free(catalog);
        catalog = NULL;
        return;
    }
    if (allocation.bytes == scratch) {
        expect('s');
        assert(scratch && !acquired && allocation.size == 1026);
        free(scratch);
        scratch = NULL;
        return;
    }
    expect('F');
    assert(acquired && allocation.bytes == backing && allocation.size == acquired);
    assert(storage[0] == 0xa5 && backing[acquired] == 0xa5);
    acquired = 0;
}

const RamAdapter host_ram = {false, NULL, try_alloc, release};

long host_read(const char *path, uint8_t *buffer, size_t capacity)
{
    expect('R');
    assert(!strcmp(path, "test.com"));
    size_t room = acquired - ENV_BYTES - COM_ENTRY;
    assert(buffer == backing + 0x110 && capacity == (room < 155499ul ? room : 155499ul));
    for (size_t i = 0; i < acquired; ++i)
        assert(backing[i] == 0);
    if (!image)
        return -1;
    size_t size = strlen(image);
    assert(size <= capacity);
    memcpy(buffer, image, size);
    return (long)size;
}

long host_read_stdin(uint8_t *buffer, size_t capacity)
{
    expect('I');
    assert(buffer == backing + 0x211 && capacity == 4);
    if (break_during_read)
        break_after = 1;
    return -1;
}

long host_seek_stdin(int32_t delta)
{
    (void)delta;
    assert(0 && "unexpected input seek");
    return -1;
}

int host_write(const uint8_t *buffer, size_t size)
{
    expect('W');
    assert(size == 1 && buffer[0] == 'X');
    return 0;
}

static void check(char **args, int status, const char *calls)
{
    int argc = 0;
    while (args[argc])
        ++argc;
    expected = calls;
    assert(alude_main(argc, args) == status);
    assert(!*expected && !acquired && !scratch && !catalog);
}

int main(void)
{
    char *args[] = {"ALUDE", "test.com", "-n", "DF0:missing", NULL};
    char limit[126];
    memset(limit, 'a', 125);
    limit[125] = 0;
    check((char *[]){"ALUDE", NULL}, 10, "");
    check((char *[]){"ALUDE", "test.com", limit, "", NULL}, 10, "");
    check((char *[]){"ALUDE", "test.com", "a\rb", NULL}, 10, "");
    check((char *[]){"ALUDE", "test.com", "a\nb", NULL}, 10, "");

    char *mapped[] = {"ALUDE", "--dos=4.00", "--catalog", "D:0:LOGS", "--", "test.com", NULL};
    check((char *[]){"ALUDE", "--dos=5.00", "test.com", NULL}, 10, "");
    check((char *[]){"ALUDE", "--catalog", "D:0:X", NULL}, 10, "");
    available = 1025;
    check(args, 10, "S"); /* Workspace unavailable before config or guest RAM. */
    available = 1026;
    fail_catalog = true;
    check(mapped, 10, "STs");
    fail_catalog = false;
    check((char *[]){"ALUDE", "--catalog", "F:0:NUL:1", "--", "test.com", NULL}, 10, "STts");
    check((char *[]){"ALUDE", "--catalog", "D:1:X", "--", "test.com", NULL}, 10, "STts");
    document_size = -1; /* Read error. */
    check(mapped, 10, "STCts");
    check(args, 10, "SCs");
    static const char malformed[] = "MaxRAM=256\nMinRAM=257";
    document = malformed;
    document_size = sizeof malformed - 1;
    check(args, 10, "SCs");
    static const char oversized[1025] = {0};
    document = oversized;
    document_size = sizeof oversized;
    check(args, 10, "SCs");

    /* The 286,736-byte request fails. One byte below the minimum including
     * the environment must not lead to a smaller attempt or a program read. */
    static const char bounds[] = "MinRAM=256\nMaxRAM=288\n";
    document = bounds;
    document_size = sizeof bounds - 1;
    available = 253967;
    check(mapped, 10, "STCAAts");
    check(args, 10, "SCAAs");
    available = 253968;
    short_block = true; /* The complete PSP segment is unavailable. */
    check(args, 10, "SCAAFs");
    short_block = false;
    image = NULL;
    check(mapped, 10, "STCAARFts");
    check(args, 10, "SCAARFs");
    image = "MZ";
    check(args, 10, "SCAARFs");
    image = "\xf4"; /* unsupported opcode */
    check(args, 10, "SCAARFs");
    image = "\xb2X\xb4\x02\xcd\x21\xc3"; /* failed AH=02h output */
    check(args, 10, "SCAARWFs");
    image = "\xba\x01\x02\xb1\x04\xb4\x3f\xcd\x21\xc3"; /* read four bytes at DS:0201 */
    check(args, 10, "SCAARIFs");
    break_after = 2; /* Pending before Read. */
    check(args, 10, "SCAARFs");
    assert(!break_after);
    break_during_read = true; /* Read returns -1 with a pending break. */
    check(args, 10, "SCAARIFs");
    assert(!break_after);
    break_during_read = false;
    image = "\xeb\xfe"; /* LOOP.COM, consume the break at the first refill. */
    break_after = 2;
    check(args, 10, "SCAARFs");
    assert(!break_after);
    image = "\xc3"; /* RET via the PSP */
    check(args, 0, "SCAARFs");
    image = "\xb8\x2a\x4c\xcd\x21"; /* exit with AL=42 */
    check(args, 42, "SCAARFs");
    image = "\xb8\x21\x25\xcd\x21\xb4\x35\xcd\x21\xc3"; /* set/get 21h */
    check(args, 0, "SCAARFs");

    /* Shrink to 0101h paragraphs, then request FFFFh. Return maximum BH
     * after fallback, still releasing the entire original allocation. */
    image = "\xbb\x01\x01\xb4\x4a\xcd\x21\xbb\xff\xff\xb4\x4a\xcd\x21\x88\xf8\xb4\x4c\xcd\x21";
    check(args, 0x3e, "SCAARFs");

    /* MOV AL,[BX+3] / MOV AH,4Ch / INT 21h: return the launch word's high byte. */
    image = "\x8a\x47\x03\xb4\x4c\xcd\x21";
    check(args, 0x40, "SCAARFs");
    static const char minimum[] = "MaxRAM=72";
    document = minimum;
    document_size = sizeof minimum - 1;
    available = 65552;
    check(args, 0x12, "SCARFs");
    document = NULL;
    document_size = 0;
    available = 647184;
    check(args, 0xa0, "SCARFs");
    return 0;
}
