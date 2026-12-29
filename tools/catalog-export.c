/* Offline Linux snapshot metadata only. Caller guarantees a stable private tree. */
#define _GNU_SOURCE
#define _FILE_OFFSET_BITS 64
#include "com.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <linux/openat2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

static int directory(int parent, const char *name)
{
    struct open_how how = {
        .flags = O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC,
        .resolve = RESOLVE_BENEATH | RESOLVE_NO_SYMLINKS |
                   RESOLVE_NO_MAGICLINKS | RESOLVE_NO_XDEV
    };
    return syscall(SYS_openat2, parent, name, &how, sizeof how);
}

static int metadata(int fd, const char *name, struct statx *st)
{
    unsigned mask = STATX_TYPE | STATX_INO | STATX_MNT_ID | STATX_NLINK | STATX_SIZE;
    return statx(fd, name, AT_NO_AUTOMOUNT | AT_SYMLINK_NOFOLLOW | AT_EMPTY_PATH,
                 mask, st) == 0 && (st->stx_mask & mask) == mask;
}

static int compare(const void *a, const void *b)
{
    return strcmp(((const DosEntry *)a)->name, ((const DosEntry *)b)->name);
}

/* Only sort the new siblings. Their one-based IDs become permanent here. */
static int collect(DIR *dir, uint64_t mount, DosDrive *drive, DosEntry *entries,
                   unsigned parent)
{
    size_t start = drive->count;
    unsigned dots = 0;
    for (;;) {
        errno = 0;
        struct dirent *item = readdir(dir);
        if (!item) {
            if (errno)
                return 0;
            break;
        }
        const char *name = item->d_name;
        if (!strcmp(name, ".") || !strcmp(name, "..")) {
            if (++dots > 2)
                return 0;
            continue;
        }
        if (drive->count == DOS_ENTRY_LIMIT || strlen(name) >= sizeof entries[0].name)
            return 0;
        struct statx st;
        if (!metadata(dirfd(dir), name, &st) || st.stx_mnt_id != mount)
            return 0;
        DosEntry *entry = &entries[drive->count++];
        strcpy(entry->name, name);
        entry->parent = parent;
        if (S_ISDIR(st.stx_mode)) {
            entry->attr = 0x10;
        } else if (S_ISREG(st.stx_mode) && st.stx_nlink == 1 && st.stx_size <= UINT32_MAX) {
            entry->attr = 0x20;
            entry->size = st.stx_size;
        } else {
            return 0;
        }
    }
    qsort(entries + start, drive->count - start, sizeof *entries, compare);
    return dos_drive_valid(drive);
}

/* Queue only validated directory paths. Reopen below the pinned root so
 * even 64 sibling directories need only one extra descriptor. */
static int enumerate(int rootfd, uint64_t mount, DosDrive *drive, DosEntry *entries)
{
    char paths[DOS_ENTRY_LIMIT + 1][64] = {"."};
    uint64_t inodes[DOS_ENTRY_LIMIT + 1];
    unsigned seen = 0;
    for (unsigned id = 0; id <= drive->count; ++id) {
        if (id && entries[id - 1].attr != 0x10)
            continue;
        int fd = directory(rootfd, paths[id]);
        if (fd < 0)
            return 0;
        struct statx st;
        if (!metadata(fd, "", &st) || st.stx_mnt_id != mount) {
            close(fd);
            return 0;
        }
        for (unsigned j = 0; j < seen; ++j) {
            if (inodes[j] == st.stx_ino) {
                close(fd);
                return 0;
            }
        }
        inodes[seen++] = st.stx_ino;
        DIR *dir = fdopendir(fd);
        if (!dir) {
            close(fd);
            return 0;
        }
        size_t start = drive->count;
        int valid = collect(dir, mount, drive, entries, id);
        if (closedir(dir) || !valid)
            return 0;
        for (size_t i = start; i < drive->count; ++i) {
            if (entries[i].attr != 0x10)
                continue;
            int n = snprintf(paths[i + 1], sizeof paths[0], "%s%s%s",
                             id ? paths[id] : "", id ? "/" : "", entries[i].name);
            if (n < 0 || (size_t)n >= sizeof paths[0])
                return 0;
        }
    }
    return 1;
}

int main(int argc, char **argv)
{
    if (argc != 2 || !*argv[1] || strchr(argv[1], '/') ||
        !strcmp(argv[1], ".") || !strcmp(argv[1], "..")) {
        fputs("usage: catalog-export child-directory\n", stderr);
        return 1;
    }
    DosEntry entries[DOS_ENTRY_LIMIT] = {0};
    DosDrive drive = {entries, 0};
    int root = directory(AT_FDCWD, argv[1]);
    struct statx st;
    int ok = root >= 0 && metadata(root, "", &st) &&
             enumerate(root, st.stx_mnt_id, &drive, entries);
    if (root >= 0 && close(root))
        ok = 0;
    if (!ok) {
        fputs("catalog-export: cannot safely represent snapshot\n", stderr);
        return 1;
    }
    for (size_t i = 0; i < drive.count; ++i) {
        const DosEntry *e = &entries[i];
        if (printf("%s%c:%u:%s", i ? " " : "", e->attr == 0x10 ? 'D' : 'F',
                   (unsigned)e->parent, e->name) < 0 ||
            (e->attr == 0x20 && printf(":%" PRIu32, e->size) < 0))
            return 1;
    }
    return puts("") == EOF || fflush(stdout) == EOF;
}
