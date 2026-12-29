#include "mapped.h"
#include <exec/memory.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <string.h>

/* 1.3 has no SameLock. Compare only live shared locks. */
static int same(BPTR a, BPTR b)
{
    const struct FileLock *x = BADDR(a), *y = BADDR(b);
    return x && y && x->fl_Task && x->fl_Task == y->fl_Task &&
           x->fl_Volume && x->fl_Volume == y->fl_Volume && x->fl_Key == y->fl_Key;
}

static int equal(const char *a, const char *b)
{
    for (;;) {
        unsigned x = (unsigned char)*a++, y = (unsigned char)*b++;
        if (x >= 'a' && x <= 'z') x -= 32;
        if (y >= 'a' && y <= 'z') y -= 32;
        if (x != y) return 0;
        if (!x) return 1;
    }
}

/* Only use one ordinary leaf supplied by this handler. Require the inverse
 * lookup to lead back to the locked directory before accepting the child. */
static BPTR descend(BPTR parent, const char *name, struct FileInfoBlock *fib)
{
    BPTR old = CurrentDir(parent);
    BPTR child = Lock((STRPTR)name, ACCESS_READ);
    CurrentDir(old);
    if (!child) return 0;
    BPTR back = ParentDir(child);
    struct FileLock *p = BADDR(parent), *q = BADDR(child);
    int ok = same(parent,back) && p->fl_Task == q->fl_Task &&
             p->fl_Volume == q->fl_Volume && p->fl_Key != q->fl_Key &&
             Examine(child,fib) && fib->fib_DirEntryType == ST_USERDIR &&
             memchr(fib->fib_FileName,0,sizeof fib->fib_FileName) &&
             equal(name,(const char *)fib->fib_FileName);
    if (back) UnLock(back);
    if (ok) return child;
    UnLock(child);
    return 0;
}

static unsigned walk(const char *root, const char *path, HostListing *list,
                     struct FileInfoBlock *fib)
{
    const char *colon = strchr(root,':');
    char name[108], part[108];
    if (!colon || root[0] == '/' || colon-root >= (int)sizeof name-1) return 21;
    memcpy(name,root,colon-root+1);
    name[colon-root+1] = 0;
    root = colon+1;
    BPTR lock = Lock((STRPTR)name,ACCESS_READ);
    if (!lock) return 21;
    unsigned error = 0;
    BPTR parent = ParentDir(lock);
    if (parent) {
        UnLock(parent);
        error = 5;
    }
    while (!error) {
        if (!Examine(lock,fib) || (fib->fib_DirEntryType != ST_ROOT &&
                                   fib->fib_DirEntryType != ST_USERDIR)) {
            error = 21;
            break;
        }
        struct FileLock *id = BADDR(lock);
        list->identity = (list->identity * 33u + id->fl_Volume) ^ (ULONG)fib->fib_Date.ds_Days ^ (ULONG)fib->fib_Date.ds_Minute ^ (ULONG)fib->fib_Date.ds_Tick;
        int configured = *root != 0;
        const char *s = configured ? root : path;
        const char *sep = strchr(s,configured ? '/' : '\\');
        size_t len = sep ? (size_t)(sep-s) : strlen(s);
        if (len >= sizeof part || (!configured && len > 12)) { error = 3; break; }
        memcpy(part,s,len);
        part[len] = 0;
        name[0] = 0;
        list->count = 0;
        list->match[0] = 0;
        while (ExNext(lock,fib)) {
            const char *leaf = (const char *)fib->fib_FileName;
            if (!memchr(leaf,0,sizeof fib->fib_FileName) || !*leaf ||
                strchr(leaf,':') || strchr(leaf,'/')) { error = 5; break; }
            int dir = fib->fib_DirEntryType == ST_USERDIR;
            if (configured) {
                if (dir && equal(leaf,part)) {
                    if (*name) { error = 5; break; }
                    strcpy(name,leaf);
                }
                continue;
            }
            if (!dir && fib->fib_DirEntryType != ST_FILE) continue;
            if (!dir && fib->fib_Size < 0) { error = 8; break; }
            error = mapped_add(list,part,leaf,dir,fib->fib_Size,
                               fib->fib_Protection & FIBF_WRITE);
            if (error) break;
        }
        if (!error && IoErr() != ERROR_NO_MORE_ENTRIES) error = 5;
        if (error || !len) break;
        const char *leaf = configured ? name : list->match;
        BPTR child = *leaf ? descend(lock,leaf,fib) : 0;
        if (!child) { error = configured ? 21 : 3; break; }
        UnLock(lock);
        lock = child;
        if (configured) root = sep ? sep+1 : "";
        else path = sep ? sep+1 : "";
    }
    UnLock(lock);
    return error;
}

unsigned host_directory(const char *root, const char *path, HostListing *list)
{
    struct Process *process = (struct Process *)FindTask(NULL);
    APTR saved = process->pr_WindowPtr;
    struct FileInfoBlock *fib = AllocMem(sizeof *fib,MEMF_CLEAR);
    if (!fib) return 8;
    process->pr_WindowPtr = (APTR)-1;
    unsigned error = walk(root,path,list,fib);
    process->pr_WindowPtr = saved;
    FreeMem(fib,sizeof *fib);
    return error;
}
