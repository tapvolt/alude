#include "ram_config.h"
#include <assert.h>
#include <string.h>

static void check_settings(RamSettings actual, RamSettings expected)
{
    assert(actual.min_kib == expected.min_kib && actual.max_kib == expected.max_kib);
    assert(actual.prefer_fast == expected.prefer_fast && actual.reserve_kib == expected.reserve_kib);
}

static void accept(const uint8_t *bytes, size_t length, RamSettings expected)
{
    RamSettings settings = {0};
    RamConfigResult result = ram_config_parse(bytes, length, &settings);
    assert(!result.error && !result.line);
    check_settings(settings, expected);
}

#define TEXT(s) (const uint8_t *)(s), sizeof(s) - 1

static void independent_defaults(void)
{
    accept(NULL, 0, (RamSettings){72, 640, true, 128});
    accept(TEXT("MinRAM=0091"), (RamSettings){91, 640, true, 128});
    accept(TEXT("MaxRAM=72"), (RamSettings){72, 72, true, 128});
    accept(TEXT("PreferFastRAM=No"), (RamSettings){72, 640, false, 128});
    accept(TEXT("SystemReserve=4194303"), (RamSettings){72, 640, true, 4194303});
    accept(TEXT("PreferFastRAM=Yes"), (RamSettings){72, 640, true, 128});
    accept(TEXT("MinRAM=640"), (RamSettings){640, 640, true, 128});
}

static void reject(const uint8_t *bytes, size_t length, unsigned line, const char *error)
{
    const RamSettings original = {91, 223, false, 17};
    RamSettings settings = original;
    RamConfigResult result = ram_config_parse(bytes, length, &settings);
    assert(result.error && !strcmp(result.error, error));
    assert(result.line == line);
    check_settings(settings, original);
}

static void mixed_lines(void)
{
    accept(TEXT("\t# MaxRAM=100\r\n\n \t MaxRAM \t= 125 \r\n"
                "SystemReserve=0\n\t \r\nPreferFastRAM =\tNo \t\nMinRAM=90"),
           (RamSettings){90, 125, false, 0});
    accept(TEXT("MinRAM=125\nMaxRAM=125\r\n"), (RamSettings){125, 125, true, 128});
    accept(TEXT(" # comment\n\t\n# end"), (RamSettings){72, 640, true, 128});
}

static void duplicate_settings(void)
{
    static const uint8_t original[] = "MaxRAM=300\r\n# ignored\n \t\r\nMinRAM=100\n"
                                      "PreferFastRAM=No\r\n\tMaxRAM = 300";
    uint8_t guarded[sizeof original + 1];
    memset(guarded, 0xa5, sizeof guarded);
    memcpy(guarded + 1, original, sizeof original - 1);
    const char *error = "duplicate RAM setting";
    reject(guarded + 1, sizeof original - 1, 6, error);
    assert(!memcmp(guarded + 1, original, sizeof original - 1));
    assert(guarded[0] == 0xa5 && guarded[sizeof original] == 0xa5);
    reject(TEXT("MinRAM=72\nMinRAM=73"), 2, error);
    reject(TEXT("SystemReserve=0\nSystemReserve=0"), 2, error);
    reject(TEXT("PreferFastRAM=Yes\nPreferFastRAM=No"), 2, error);
}

static void malformed_fields(void)
{
    const char *syntax = "expected key=value";
    reject(TEXT("MaxRAM=100=200"), 1, syntax);
    reject(TEXT("MinRAM==72"), 1, syntax);
    reject(TEXT("MinRAM 72"), 1, syntax);
    reject(TEXT("\t =72"), 1, syntax);
    reject(TEXT("SystemReserve= \t"), 1, syntax);
    reject(TEXT("=\n"), 1, syntax);
    reject(TEXT("minram=72"), 1, "unknown RAM setting");
    reject(TEXT("MaxRAMExtra=72"), 1, "unknown RAM setting");
    reject(TEXT("PreferFastRAM=yes"), 1, "PreferFastRAM must be Yes or No");
    reject(TEXT("PreferFastRAM=0"), 1, "PreferFastRAM must be Yes or No");
    reject(TEXT("PreferFastRAM=No # comment"), 1, "PreferFastRAM must be Yes or No");
}

static void invalid_numbers(void)
{
    const char *decimal = "expected unsigned decimal KiB";
    reject(TEXT("MinRAM=+72"), 1, decimal);
    reject(TEXT("SystemReserve=-0"), 1, decimal);
    reject(TEXT("MinRAM=0x48"), 1, decimal);
    reject(TEXT("MaxRAM=64 0"), 1, decimal);
    reject(TEXT("MinRAM=72KiB"), 1, decimal);
    reject(TEXT("MaxRAM=200 # comment"), 1, decimal);
    const char *overflow = "decimal value exceeds 32 bits";
    reject(TEXT("SystemReserve=4294967296"), 1, overflow);
    reject(TEXT("MinRAM=4294967368"), 1, overflow); /* Would wrap to 72. */
    reject(TEXT("MaxRAM=99999999999999999999999999999999999999"), 1, overflow);
    reject(TEXT("SystemReserve=4294967295"), 1, "SystemReserve exceeds byte count limit");
    reject(TEXT("MinRAM=91\r\nSystemReserve=4194304\n# end"), 2,
           "SystemReserve exceeds byte count limit");
}

static void invalid_totals(void)
{
    const char *min = "MinRAM must be 72 to 640 KiB";
    const char *max = "MaxRAM must be 72 to 640 KiB";
    reject(TEXT("MinRAM=71"), 1, min);
    reject(TEXT("\nMinRAM=641\nPreferFastRAM=No"), 2, min);
    reject(TEXT("MaxRAM=71"), 1, max);
    reject(TEXT("MaxRAM=641\nMinRAM=91"), 1, max);
    const char *conflict = "MinRAM exceeds MaxRAM";
    reject(TEXT("MaxRAM=90\n# gap\r\nMinRAM=91\nSystemReserve=0"), 3, conflict);
    reject(TEXT("MinRAM=640\r\nMaxRAM=639\n"), 2, conflict);
}

static void invalid_bytes(void)
{
    const char *error = "expected printable ASCII, tab, LF or CRLF";
    reject(TEXT("# ok\r\n# bad\0comment\n"), 2, error);
    reject(TEXT("MinRAM=72\0"), 1, error);
    reject(TEXT("\n # \xff"), 2, error);
    reject(TEXT("#\x7f"), 1, error);
    reject(TEXT("\vMinRAM=72"), 1, error);
    reject(TEXT("MaxRAM=200\r"), 1, error);
    reject(TEXT("# comment\rMinRAM=91\n"), 1, error);
    reject(TEXT("\r\r\n"), 1, error);
}

static void invalid_arguments(void)
{
    reject(NULL, 1, 0, "invalid settings buffer");
    RamConfigResult result = ram_config_parse(NULL, 0, NULL);
    assert(result.error && !strcmp(result.error, "invalid settings buffer") && !result.line);
}

static void input_limit(void)
{
    static uint8_t bytes[1025];
    memset(bytes, ' ', sizeof bytes);
    memcpy(bytes + 1015, "MaxRAM=92", 9);
    bytes[1024] = '0'; /* Outside the span: 92, not 920. */
    accept(bytes, 1024, (RamSettings){72, 92, true, 128});
    reject(bytes, 1025, 0, "settings exceed 1024 bytes");
    reject(bytes + 1024, SIZE_MAX, 0, "settings exceed 1024 bytes");

    /* End exactly at the array boundary, including a truncated CRLF. */
    memset(bytes, '\n', sizeof bytes);
    memcpy(bytes + 1016, "MinRAM=93", 9);
    accept(bytes + 1, 1024, (RamSettings){93, 640, true, 128});
    bytes[1024] = '\r';
    reject(bytes + 1, 1024, 1016, "expected printable ASCII, tab, LF or CRLF");
}

static void sections(void)
{
    RamSettings settings;
    DriveSettings opts;
    DisplayMode mode;
    RamConfigResult rc = launch_parse(TEXT(
        "PreferFastRAM=No\n [General] \r\nDOSVersion = 4.00\nDefaultDrive=z:\n"
        "[Drives]\na: = DF0:\nZ:=DH1:GAMES\nC:=/tmp/Test\n"
        "[Memory]\nMinRAM=80\nMaxRAM=192\nDisplay=CLI\n"), &settings, &mode, &opts);
    assert(!rc.error && opts.current == 25 && opts.count == 3 && opts.version == DOS_400);
    assert(mode == DISPLAY_CLI && settings.min_kib == 80 && !settings.prefer_fast);
    assert(opts.length[25] == 9 && !memcmp(opts.root[25], "DH1:GAMES", 9));
    assert(opts.length[0] == 4 && !memcmp(opts.root[0], "DF0:", 4));
    const char *bad[] = {"[Drives]\nC:=DH0:DOS\nc:=RAM:", "[General]\nDOSVersion=4",
        "[General]\nDefaultDrive=AA:", "[Drives]\nC:=DH0:/etc", "[Drives]\nC:=ROOT",
        "[Drives]\nC:=DH0:a/../b", "[Drives]\nC:=/tmp//b", "[Drives]\nC:=DH0:DOS:",
        "[Drives]\nC:=DH0:DOS # files", "[Drives]\nC:=DH0:DOS/", "[General]\n[General]",
        "[General]\nDefaultDrive=A:\n[Drives]\nC:=RAM:", "[Memory]\nDOSVersion=4.00"};
    for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
        rc = launch_parse((const uint8_t *)bad[i],strlen(bad[i]),&settings,&mode,&opts);
        assert(rc.error && opts.count == 3 && opts.current == 25);
    }
    uint8_t long_root[268] = "[Drives]\nC:=/";
    memset(long_root+13, 'a', sizeof long_root-13);
    assert(launch_parse(long_root,sizeof long_root,&settings,&mode,&opts).error);
    assert(!launch_parse(long_root,sizeof long_root-1,&settings,&mode,&opts).error);
    assert(opts.length[2] == 255);
}

int main(void)
{
    sections();
    independent_defaults();
    mixed_lines();
    duplicate_settings();
    malformed_fields();
    invalid_numbers();
    invalid_totals();
    invalid_bytes();
    invalid_arguments();
    input_limit();
    return 0;
}
