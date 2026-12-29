#include "guest_memory.h"
#include <assert.h>
#include "console.h"

static uint8_t bytes[65536];

static void image_span(void)
{
    GuestMemory memory = {.bytes = bytes, sizeof bytes, 0x10000, sizeof bytes};
    uint8_t *image;

    /* The 65,279th byte probes oversize at FFFEh, not FFFFh. */
    bytes[0xffff] = 0x5a;
    assert(guest_borrow_mut(&memory, 0x1000, 0x0100, 65279, &image));
    assert(image == bytes + 0x100);
    image[65278] = 0xab;
    assert(bytes[0xfffe] == 0xab && bytes[0xffff] == 0x5a);
    assert(!guest_borrow_mut(&memory, 0x1000, 0x0100, 65281, &image));
    assert(image == bytes + 0x100);
}

static void com_addresses(void)
{
    GuestMemory memory = {.bytes = bytes, sizeof bytes, 0x10000, sizeof bytes};
    uint8_t value;

    assert(guest_write8(&memory, 0x1000, 0, 0xcd) && bytes[0] == 0xcd);
    assert(guest_write8(&memory, 0x1000, 0x100, 0xc3) && bytes[0x100] == 0xc3);
    assert(guest_read8(&memory, 0x1010, 0, &value) && value == 0xc3);
    assert(guest_write8(&memory, 0x1010, 0, 0x90));
    assert(guest_read8(&memory, 0x1000, 0x100, &value) && value == 0x90);
    assert(guest_mapped(&memory, 0x1000, 0xffff));
    assert(guest_write8(&memory, 0x1000, 0xffff, 0x12) && bytes[0xffff] == 0x12);
    assert(!guest_mapped(&memory, 0x2000, 0));
    assert(!guest_write8(&memory, 0x2000, 0, 0) && bytes[0] == 0xcd);
    assert(!guest_read8(&memory, 0xffff, 0xffff, &value) && value == 0x90);
    assert(!guest_read8(&memory, 0x1000, 0, NULL));
}

static void word_boundaries(void)
{
    uint8_t guarded[] = {0xaa, 0x56, 0x34, 0xbb};
    GuestMemory memory = {.bytes = guarded + 1, 3, 0x1ffff, 2};
    uint16_t value = 0xdead;

    /* Both bytes are mapped, but only one spelling permits a word. */
    assert(guest_mapped(&memory, 0x1000, 0xffff));
    assert(!guest_read16(&memory, 0x1000, 0xffff, &value) && value == 0xdead);
    assert(!guest_write16(&memory, 0x1000, 0xffff, 0));
    assert(guest_read16(&memory, 0x1fff, 0x000f, &value) && value == 0x3456);
    assert(guest_write16(&memory, 0x1fff, 0x000f, 0xabcd));
    assert(guarded[1] == 0xcd && guarded[2] == 0xab);
    assert(!guest_read16(&memory, 0x1fff, 0x000f, NULL));

    /* Neither adjacent byte is mapped, even with spare capacity on the right. */
    assert(!guest_mapped(&memory, 0x1fff, 0x000e));
    assert(!guest_mapped(&memory, 0x2000, 1));
    assert(!guest_write16(&memory, 0x1fff, 0x000e, 0));
    assert(!guest_write16(&memory, 0x2000, 0, 0));
    assert(!guest_read16(&memory, 0x2000, 0, &value) && value == 0x3456);
    assert(guarded[0] == 0xaa && guarded[1] == 0xcd);
    assert(guarded[2] == 0xab && guarded[3] == 0xbb);
}

static void span_limits(void)
{
    GuestMemory memory = {.bytes = bytes, sizeof bytes, 0, sizeof bytes};
    const uint8_t *text;
    uint8_t *dest = bytes;

    assert(guest_borrow(&memory, 0, 0, 65536, &text) && text == bytes);
    assert(!guest_borrow(&memory, 0, 1, 65536, &text) && text == bytes);
    assert(!guest_borrow(&memory, 0, 1, SIZE_MAX, &text) && text == bytes);
#if SIZE_MAX > UINT32_MAX
    assert(!guest_borrow(&memory, 0, 0, (size_t)UINT32_MAX + 2, &text));
#endif
    assert(guest_borrow(&memory, 0xffff, 0xffff, 0, &text) && !text);
    assert(guest_borrow_mut(&memory, 0xffff, 0xffff, 0, &dest) && !dest);
    assert(!guest_borrow(&memory, 0, 0, 1, NULL));
    assert(!guest_borrow_mut(&memory, 0, 0, 1, NULL));
}

static void invalid_maps(void)
{
    GuestMemory invalid[] = {
        {.bytes = NULL, 1, 0, 1},
        {.bytes = bytes, sizeof bytes, 0, 0},
        {.bytes = bytes, 0, 0, 1},
        {.bytes = bytes, sizeof bytes, 0, 65537},
        {.bytes = bytes, sizeof bytes, 0xfffff, 2},
        {.bytes = bytes, sizeof bytes, 0x100000, 1},
        {.bytes = bytes, sizeof bytes, UINT32_MAX, 1}
    };
    uint8_t *dest = bytes;
    assert(!guest_borrow_mut(NULL, 0, 0, 0, &dest));
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
        assert(!guest_borrow_mut(&invalid[i], 0, 0, 0, &dest));
        assert(!guest_mapped(&invalid[i], 0, 0));
        assert(dest == bytes);
    }
}

static void linear_limit(void)
{
    uint8_t last[] = {0, 0xa5};
    GuestMemory high = {.bytes = last, sizeof last, 0xfffff, 1};
    GuestMemory low = {.bytes = bytes, sizeof bytes, 0, sizeof bytes};
    uint16_t word = 0x1234;

    assert(guest_write8(&high, 0xffff, 0x000f, 0x78));
    assert(!guest_read16(&high, 0xffff, 0x000f, &word) && word == 0x1234);
    assert(!guest_write16(&high, 0xffff, 0x000f, 0));
    assert(last[0] == 0x78 && last[1] == 0xa5);

    /* Neither 100000h nor 10FFEFh may wrap into low RAM. */
    bytes[0] = 0xaa;
    bytes[0xffef] = 0xbb;
    assert(!guest_write8(&low, 0xffff, 0x0010, 0));
    assert(!guest_write8(&low, 0xffff, 0xffff, 0));
    assert(bytes[0] == 0xaa && bytes[0xffef] == 0xbb);
}

static void empty_lead_bytes(void)
{
    GuestMemory map = {.bytes = bytes, sizeof bytes, 0x1ff0, sizeof bytes};
    const uint8_t *span;
    uint16_t word = 0x1234;
    uint8_t byte = 0xaa;
    bytes[0] = 0x77;
    assert(guest_dbcs_available(&map));
    assert(!guest_data16(&map, GUEST_DOS_DATA, 0x1fe, 14, &word));
    assert(!guest_data8(&map, GUEST_RAM_ONLY, 0, 0x1fee, &byte));
    assert(!guest_data8(&map, GUEST_DISPLAY_UNAVAILABLE, 0, 0x1fef, &byte));
    assert(!guest_data8(&map, GUEST_DOS4_DATA, 0, 0x1fed, &byte) && byte == 0xaa);
    assert(!guest_data16(&map, GUEST_DOS4_DATA, 0, 0x1fed, &word) && word == 0x1234);
    assert(!guest_data16(&map, GUEST_DOS4_DATA, 0, 0x1fef, &word) && word == 0x1234);
    assert(guest_data16(&map, GUEST_DOS4_DATA, 0x1fe, 14, &word) && !word);
    assert(guest_data8(&map, GUEST_DOS4_DATA, 0x1fd, 30, &byte) && !byte);
    assert(guest_data8(&map, GUEST_DOS4_DATA, 0, 0x1fef, &byte) && !byte);
    assert(guest_data8(&map, GUEST_DOS4_DATA, 0, 0x1ff0, &byte) && byte == 0x77);
    assert(guest_data8(&map, GUEST_DOS4_DATA, 0xf000, 0xfff5, &byte) && !byte);
    assert(guest_data16(&map, GUEST_DOS4_DATA, 0, 0x44a, &word) && !word);
    assert(!guest_borrow(&map, 0x1fe, 14, 2, &span));
    assert(!guest_write16(&map, 0x1fe, 14, 1));
    assert(!guest_write8(&map, 0, 0x1fef, 1));
    assert(!guest_read16(&map, 0, 0x1fee, &word));
    assert(!guest_mapped(&map, 0, 0x1fee));
    assert(bytes[0] == 0x77);
    map.base = 0x1fef;
    assert(!guest_dbcs_available(&map));
    assert(!guest_data8(&map, GUEST_DOS4_DATA, 0, 0x1fee, &byte));
    assert(guest_data8(&map, GUEST_DOS4_DATA, 0, 0x1fef, &byte) && byte == 0x77);
    map.base = 0x1fee;
    assert(!guest_dbcs_available(&map));
    assert(guest_data16(&map, GUEST_DOS4_DATA, 0, 0x1fee, &word) && (word & 255) == 0x77);
    assert(!guest_dbcs_available(NULL));
}

static void unavailable_date(void)
{
    GuestMemory map = {.bytes = bytes, sizeof bytes, 0x1ff0, sizeof bytes};
    uint8_t byte = 0xaa;
    uint16_t word = 0xabcd;
    const uint8_t *span;
    uint8_t *dest;
    assert(guest_data16(&map, GUEST_DOS_DATA, 0x40, 0x4b, &word) && word == 0);
    for (unsigned i = 0; i < 8; ++i) {
        uint16_t offset = 0xfff5 + i;
        byte = 0xaa;
        word = 0xabcd;
        assert(!guest_data8(&map, GUEST_RAM_ONLY, 0xf000, offset, &byte));
        assert(!guest_data8(&map, GUEST_DISPLAY_UNAVAILABLE, 0xf000, offset, &byte));
        assert(!guest_read8(&map, 0xf000, offset, &byte) && byte == 0xaa);
        assert(!guest_mapped(&map, 0xf000, offset));
        assert(!guest_write8(&map, 0xf000, offset, 1));
        assert(!guest_write16(&map, 0xf000, offset, 1));
        assert(!guest_borrow(&map, 0xf000, offset, 1, &span));
        assert(!guest_borrow_mut(&map, 0xf000, offset, 1, &dest));
        assert(!guest_data16(&map, GUEST_DOS_DATA, 0xf000, offset, &word) && word == 0xabcd);
        assert(guest_data8(&map, GUEST_DOS_DATA, 0xf000, offset, &byte) && !byte);
        byte = 0xaa;
        assert(guest_data8(&map, GUEST_DOS_DATA, 0xffff, 5 + i, &byte) && !byte);
    }
    byte = 0xaa;
    assert(guest_data8(&map, GUEST_DOS_DATA, 0xf000, 0xfffe, &byte) && byte == 0xfe);
    assert(guest_data8(&map, GUEST_DOS4_DATA, 0xffff, 14, &byte) && byte == 0xfe);
    assert(!guest_data8(&map, GUEST_RAM_ONLY, 0xffff, 14, &byte));
    assert(!guest_data8(&map, GUEST_DOS_DATA, 0xffff, 15, &byte));
    assert(!guest_data16(&map, GUEST_DOS_DATA, 0xffff, 14, &word));
    assert(!guest_write8(&map, 0xf000, 0xfffe, 0));
    byte = 0xaa;
    assert(!guest_data8(&map, GUEST_DOS_DATA, 0xf000, 0xfff4, &byte));
    assert(!guest_data8(&map, GUEST_DOS_DATA, 0xf000, 0xfffd, &byte));
    assert(!guest_data8(&map, GUEST_DOS_DATA, 0xf000, 0xfff5, NULL));
    assert(!guest_data8(NULL, GUEST_DOS_DATA, 0xf000, 0xfff5, &byte));
    map.length = map.capacity + 1;
    assert(!guest_data8(&map, GUEST_DOS_DATA, 0xf000, 0xfff5, &byte) && byte == 0xaa);
    map.base = 0xffff5;
    map.length = 1;
    bytes[0] = 0x39;
    assert(guest_data8(&map, GUEST_DOS_DATA, 0xf000, 0xfff5, &byte) && byte == 0x39);
    assert(!guest_data16(&map, GUEST_DOS_DATA, 0xf000, 0xfff5, &word) && word == 0xabcd);
}

static void display_data(void)
{
    GuestMemory map = {.bytes = bytes, sizeof bytes, 0x1ff0, sizeof bytes};
    GuestDataMode mode = GUEST_DISPLAY_UNAVAILABLE;
    uint8_t byte = 0xaa;
    uint16_t word = 0xabba;
    assert(!guest_data8(&map, GUEST_RAM_ONLY, 0x40, 0x4a, &byte) && byte == 0xaa);
    assert(!guest_data16(&map, GUEST_RAM_ONLY, 0x40, 0x4c, &word) && word == 0xabba);
    for (unsigned offset = 0x49; offset <= 0x4e; ++offset) {
        int inside = offset >= 0x4a && offset <= 0x4d;
        byte = 0xaa;
        word = 0xabba;
        assert(guest_data8(&map, mode, 0x40, offset, &byte) == inside);
        assert(byte == (inside ? 0 : 0xaa));
        int whole = inside && offset < 0x4d;
        assert(guest_data16(&map, mode, 0x41, offset - 16, &word) == whole);
        assert(word == (whole ? 0 : 0xabba));
        assert(!guest_mapped(&map, 0x40, offset));
        assert(!guest_write8(&map, 0x40, offset, 1));
        assert(!guest_write16(&map, 0x40, offset, 1));
    }
    const uint8_t *span;
    assert(!guest_borrow(&map, 0x40, 0x4a, 1, &span));
    assert(!guest_data8(&map, mode, 0x40, 0x4a, NULL));
    assert(!guest_data16(&map, mode, 0x40, 0x4a, NULL));
    map.base = 0x44a;
    map.length = 2;
    bytes[0] = 0x34;
    bytes[1] = 0x12;
    assert(guest_data8(&map, mode, 0, 0x44a, &byte) && byte == 0x34);
    assert(guest_data16(&map, mode, 0, 0x44a, &word) && word == 0x1234);
    assert(!guest_data16(&map, mode, 0, 0x44b, &word) && word == 0x1234);
    map.base = 0x44b;
    assert(!guest_data16(&map, mode, 0, 0x44a, &word) && word == 0x1234);
    map.length = 0;
    assert(!guest_data8(&map, mode, 0, 0x44a, &byte) && byte == 0x34);
    assert(!guest_data16(NULL, mode, 0, 0x44a, &word) && word == 0x1234);
    map.length = map.capacity + 1;
    assert(!guest_data16(&map, mode, 0, 0x44a, &word) && word == 0x1234);
}

static TextDisplay video;
static TextDisplay *attach(int present)
{
    assert(present);
    return &video;
}

static void colour_data(void)
{
    Console console = {.acquire = attach};
    GuestMemory m = {.bytes = bytes, sizeof bytes, 0x2000, sizeof bytes, &console};
    uint16_t w = 99;
    uint8_t ch = 42;
    assert(!guest_write16(&m,0xb800,0x7fff,1) && !console.mapped);
    assert(!guest_read8(&m,0xc000,0,&ch) && ch == 42);
    assert(!guest_read16(&m,0xb000,0xffff,&w) && w == 99);
    assert(!guest_read16(&m,0xb7ff,15,&w) && w == 99);
    assert(guest_write16(&m,0xb7ff,17,0xdbfe));
    assert(video.bytes[0][1] == 0xfe && video.bytes[0][2] == 0xdb);
    assert(guest_read16(&m,0xb800,1,&w) && w == 0xdbfe);
    assert(guest_write16(&m,0xb800,4095,0xabc4));
    assert(video.bytes[0][4095] == 0xc4 && video.bytes[1][0] == 0xab);
    assert(guest_write8(&m,0xbfff,15,0x55));
    assert(!guest_write16(&m,0xbfff,15,0xabcd));
    assert(guest_read8(&m,0xb800,32767,&ch) && ch == 0x55);
    assert(!guest_mapped(&m,0xb800,0));
    const uint8_t *p;
    assert(!guest_borrow(&m,0xb800,0,1,&p));
}

int main(void)
{
    colour_data();
    empty_lead_bytes();
    unavailable_date();
    display_data();
    image_span();
    com_addresses();
    word_boundaries();
    span_limits();
    invalid_maps();
    linear_limit();
    return 0;
}
