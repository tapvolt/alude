/* Trusted configuration, untrusted leaves. Directory metadata only. */
#define _GNU_SOURCE
#define _FILE_OFFSET_BITS 64
#define _DARWIN_C_SOURCE
#include "mapped.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#if defined(__linux__)
#include <linux/openat2.h>
#include <sys/syscall.h>
#endif

#if (defined(__linux__) && defined(SYS_openat2)) || (defined(__APPLE__) && defined(O_NOFOLLOW_ANY))
static int directory(int parent, const char *name)
{
    int flags = O_CLOEXEC | O_NOFOLLOW | O_DIRECTORY | O_RDONLY;
#if defined(__linux__)
    struct open_how how = {
        .flags = flags,
        .resolve = RESOLVE_NO_SYMLINKS | RESOLVE_NO_MAGICLINKS
    };
    if (parent != AT_FDCWD) how.resolve |= RESOLVE_BENEATH | RESOLVE_NO_XDEV;
    return (int)syscall(SYS_openat2,parent,name,&how,sizeof how);
#else
    return openat(parent,name,flags | O_NOFOLLOW_ANY);
#endif
}

static int metadata(int fd, const char *leaf, struct stat *st)
{
#if defined(__linux__)
    /* O_PATH pins metadata without opening the special file or its contents. */
    struct open_how how = {
        .flags = O_PATH | O_NOFOLLOW | O_CLOEXEC,
        .resolve = RESOLVE_BENEATH | RESOLVE_NO_XDEV | RESOLVE_NO_SYMLINKS |
                   RESOLVE_NO_MAGICLINKS
    };
    int item = syscall(SYS_openat2,fd,leaf,&how,sizeof how);
    if (item < 0) return errno == EXDEV || errno == ELOOP ? 0 : -1;
    int ok = fstat(item,st);
    close(item);
    return ok ? -1 : 1;
#else
    if (fstatat(fd,leaf,st,AT_SYMLINK_NOFOLLOW)) return -1;
#ifdef SF_FIRMLINK
    if (st->st_flags & SF_FIRMLINK) return 0;
#endif
    return 1;
#endif
}

static unsigned enumerate(int fd, const char *wanted, HostListing *list)
{
    DIR *dir = fdopendir(fd);
    if (!dir) {
        close(fd);
        return 5;
    }
    unsigned error = 0;
    struct stat parent;
    if (fstat(fd,&parent)) error = 5;
    list->count = 0;
    list->match[0] = 0;
    while (!error) {
        errno = 0;
        struct dirent *item = readdir(dir);
        if (!item) {
            if (errno) error = 5;
            break;
        }
        const char *name = item->d_name;
        if (name[0] == '.') continue;
        struct stat st;
        int rc = metadata(fd,name,&st);
        if (rc < 0) { error = 5; break; }
        if (!rc || st.st_dev != parent.st_dev) continue;
        int is_dir = S_ISDIR(st.st_mode);
        if (!is_dir && (!S_ISREG(st.st_mode) || st.st_nlink != 1)) continue;
        if (!is_dir && (st.st_size < 0 || (uint64_t)st.st_size > UINT32_MAX)) {
            error = 8;
            break;
        }
        error = mapped_add(list,wanted,name,is_dir,st.st_size,!(st.st_mode & 0222));
    }
    if (closedir(dir)) return 5;
    if (error) return error;
    list->identity = list->identity * 33u + (uint32_t)parent.st_dev;
    list->identity = list->identity * 33u + (uint32_t)parent.st_ino;
    return 0;
}

unsigned host_directory(const char *root, const char *path, HostListing *list)
{
    if (*root != '/') return 21;
    int anchor = directory(AT_FDCWD,root);
    if (anchor < 0) return errno == EACCES ? 5 : 21;
    char relative[MAP_PATH];
    unsigned used = 0, error = 0;
    for (;;) {
        /* Each descent restarts from the pinned authority. Consume only
         * enumerated host spellings, even for a case-insensitive guest. */
        int fd = directory(anchor,used ? relative : ".");
        if (fd < 0) { error = 3; break; }
        char component[13];
        unsigned n = 0;
        while (*path && *path != '\\') {
            if (n == sizeof component-1) {
                close(fd);
                error = 3;
                goto done;
            }
            component[n++] = *path++;
        }
        component[n] = 0;
        error = enumerate(fd, n ? component : NULL, list);
        if (error || !n) break;
        if (!list->match[0] || used + !!used + n >= sizeof relative) {
            error = 3;
            break;
        }
        if (used) relative[used++] = '/';
        strcpy(relative + used,list->match);
        used += n;
        if (*path) ++path;
    }
done:
    close(anchor);
    return error;
}
#else
unsigned host_directory(const char *root, const char *path, HostListing *list)
{
    (void)root; (void)path; (void)list;
    return 21;
}
#endif
