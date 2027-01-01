// Disk operations for macOS and Linux, with the same contract as `drain_fs.c`: no links are
// followed, nothing is read and it only acts. Errors use the Windows numbers the Blood side knows.
//
// Unix cannot move or delete by descriptor. A handle remembers the open parent folder, the name and
// the identity of the object, and every change checks that identity again right before acting.
#if defined(__linux__)
#define _GNU_SOURCE
#endif
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <sys/attr.h>
#include <sys/mount.h>
#include <sys/param.h>
#else
#include <sys/syscall.h>
#include <sys/vfs.h>
#endif

#define ATTR_DIR 0x10
#define ATTR_REPARSE 0x400
#define ATTR_SYMLINK 0x10000
#define NO_MORE 18
#define PATH_CAP 4096

#ifndef RENAME_NOREPLACE
#define RENAME_NOREPLACE 1u
#endif

typedef struct {
    int fd;          // folder or lock file, -1 for anything else
    int parent;      // folder that contains it, -1 if there is none
    bool own_parent;
    bool foreign;    // another file system is mounted here
    dev_t dev;
    ino_t ino;
    DIR *dir;
    char name[1024];
} Handle;

enum { LOOK, LIST, MOVE, DELETE, RECEIVE, OWNER, KINDS };

static int32_t code_of(int e) {
    switch (e) {
    case 0: return 0;
    case ENOENT: return 2;
    case ENOTDIR: case ELOOP: return 3;
    case EACCES: case EPERM: return 5;
    case EROFS: return 19;
    case EXDEV: return 17;
    case EBUSY: case ETXTBSY: return 32;
    case EWOULDBLOCK: return 33;
    case EEXIST: case ENOTEMPTY: return 183;
    case EINVAL: return 123;
    case ENOSPC: case EDQUOT: return 112;
    case ENAMETOOLONG: return 206;
    default: return 10000 + e;
    }
}

static int32_t last(void) { return errno ? code_of(errno) : 10000; }

// Zero-terminated copy. A zero in the middle would cut the path somewhere else.
static bool text(const uint8_t *from, size_t len, char *out, size_t cap) {
    if (!len || len >= cap || memchr(from, 0, len)) return false;
    memcpy(out, from, len);
    out[len] = 0;
    return true;
}

static bool absolute(const uint8_t *path, size_t len, char *out) {
    if (!text(path, len, out, PATH_CAP) || out[0] != '/') return false;
    while (len > 1 && out[len - 1] == '/') out[--len] = 0;
    return true;
}

static bool simple_name(const char *n) {
    return n[0] && strlen(n) < sizeof ((Handle *)0)->name && !strchr(n, '/') && strcmp(n, ".") && strcmp(n, "..");
}

static int open_folder(int at, const char *name, bool look) {
    int flags = O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC;
#if defined(__linux__)
    // Looking at a folder does not need permission to list it.
    if (look) flags = O_PATH | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC;
#else
    (void)look;
#endif
    return openat(at, name, flags);
}

static bool same(const Handle *h, const struct stat *s) { return s->st_dev == h->dev && s->st_ino == h->ino; }

static bool now(const Handle *h, struct stat *s) {
    int r = h->fd >= 0 ? fstat(h->fd, s) : fstatat(h->parent, h->name, s, AT_SYMLINK_NOFOLLOW);
    if (r) return false;
    if (!same(h, s)) { errno = ENOENT; return false; }
    return true;
}

void drain_fs_close(uint64_t raw) {
    Handle *h = (Handle *)(uintptr_t)raw;
    if (!h) return;
    if (h->dir) closedir(h->dir);
    if (h->fd >= 0) close(h->fd);
    if (h->own_parent && h->parent >= 0) close(h->parent);
    free(h);
}

// Fills the handle from the name inside `h->parent`, without following a link.
static int32_t settle(Handle *h, uint32_t kind, bool dir) {
    struct stat s, opened;
    if (fstatat(h->parent, h->name, &s, AT_SYMLINK_NOFOLLOW)) return last();
    if (dir && !S_ISDIR(s.st_mode)) return 3;
    h->dev = s.st_dev;
    h->ino = s.st_ino;
    if (!S_ISDIR(s.st_mode)) return 0;
    h->fd = open_folder(h->parent, h->name, kind == LOOK);
    if (h->fd < 0) return last();
    if (fstat(h->fd, &opened)) return last();
    return same(h, &opened) ? 0 : 2;
}

int32_t drain_fs_open(const uint8_t *path, size_t len, uint32_t kind, uint32_t pinned, uint64_t *out) {
    char p[PATH_CAP];
    (void)pinned;
    *out = 0;
    if (kind >= KINDS || !absolute(path, len, p)) return 123;
    Handle *h = calloc(1, sizeof *h);
    if (!h) return 10000 + ENOMEM;
    h->fd = h->parent = -1;
    int32_t code = 0;
    struct stat s;
    // The scan opens every folder: the short way first.
    if (kind == LIST || !strcmp(p, "/")) {
        h->fd = open_folder(AT_FDCWD, p, kind == LOOK);
        if (h->fd >= 0) {
            if (fstat(h->fd, &s)) code = last();
            else { h->dev = s.st_dev; h->ino = s.st_ino; }
            if (code) drain_fs_close((uint64_t)(uintptr_t)h);
            else *out = (uint64_t)(uintptr_t)h;
            return code;
        }
        if (errno != ELOOP && errno != ENOTDIR) { code = last(); free(h); return code; }
    }
    char *cut = strrchr(p, '/');
    if (!simple_name(cut + 1)) { free(h); return 123; }
    strcpy(h->name, cut + 1);
    if (cut == p) cut++;
    *cut = 0;
#if defined(__linux__)
    h->parent = open(p, O_PATH | O_DIRECTORY | O_CLOEXEC);
#else
    h->parent = open(p, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
#endif
    h->own_parent = true;
    code = h->parent < 0 ? last() : settle(h, kind, false);
    if (code) drain_fs_close((uint64_t)(uintptr_t)h);
    else *out = (uint64_t)(uintptr_t)h;
    return code;
}

// The parent handle has to stay open while the child is in use.
int32_t drain_fs_open_child(uint64_t parent, const uint8_t *name, size_t len, uint32_t kind, uint32_t pinned, uint32_t dir, uint64_t *out) {
    const Handle *up = (const Handle *)(uintptr_t)parent;
    (void)pinned;
    *out = 0;
    if (!up || up->fd < 0 || kind >= KINDS) return 123;
    Handle *h = calloc(1, sizeof *h);
    if (!h) return 10000 + ENOMEM;
    h->fd = -1;
    h->parent = up->fd;
    int32_t code = text(name, len, h->name, sizeof h->name) && simple_name(h->name) ? settle(h, kind, dir != 0) : 123;
    h->foreign = !code && h->dev != up->dev;
    if (code) drain_fs_close((uint64_t)(uintptr_t)h);
    else *out = (uint64_t)(uintptr_t)h;
    return code;
}

// Volume identity: it has to survive a restart, and device numbers do not always do.

static uint32_t mix(uint32_t n, const void *data, size_t len) {
    const uint8_t *p = data;
    for (size_t i = 0; i < len; i++) n = (n ^ p[i]) * 16777619u;
    return n;
}

static uint32_t volume_number(int fd, const char *path, dev_t dev) {
    uint32_t n = 2166136261u;
#if defined(__APPLE__)
    struct { uint32_t size; uint8_t uuid[16]; } __attribute__((packed)) got = {0};
    struct attrlist want = { .bitmapcount = ATTR_BIT_MAP_COUNT, .volattr = ATTR_VOL_INFO | ATTR_VOL_UUID };
    struct statfs v;
    if (!(fd >= 0 ? fstatfs(fd, &v) : statfs(path, &v)) && !getattrlist(v.f_mntonname, &want, &got, sizeof got, 0)) return mix(n, got.uuid, 16);
#else
    DIR *d = opendir("/dev/disk/by-uuid");
    if (d) {
        struct dirent *e;
        struct stat s;
        while ((e = readdir(d))) {
            if (e->d_name[0] == '.' || fstatat(dirfd(d), e->d_name, &s, 0) || s.st_rdev != dev) continue;
            n = mix(n, e->d_name, strlen(e->d_name));
            closedir(d);
            return n;
        }
        closedir(d);
    }
    struct statfs v;
    if (!(fd >= 0 ? fstatfs(fd, &v) : statfs(path, &v))) {
        static const char zero[sizeof v.f_fsid];
        if (memcmp(&v.f_fsid, zero, sizeof zero)) return mix(n, &v.f_fsid, sizeof v.f_fsid);
    }
#endif
    return mix(n, &dev, sizeof dev);
}

static uint32_t volume_of(int fd, const char *path, dev_t dev) {
    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    static struct { dev_t dev; uint32_t number; } known[32];
    static size_t count;
    uint32_t n = 0;
    pthread_mutex_lock(&lock);
    for (size_t i = 0; i < count && !n; i++) if (known[i].dev == dev) n = known[i].number;
    if (!n) {
        n = volume_number(fd, path, dev);
        if (!n) n = 1;
        if (count < sizeof known / sizeof *known) { known[count].dev = dev; known[count++].number = n; }
    }
    pthread_mutex_unlock(&lock);
    return n;
}

// FILETIME, the unit the Blood side stores: 100 ns since 1601.
static int64_t filetime(int64_t s, int64_t ns) { return s * 10000000 + ns / 100 + 116444736000000000; }

#if defined(__APPLE__)
#define MODIFIED(s) filetime((s).st_mtimespec.tv_sec, (s).st_mtimespec.tv_nsec)
#else
#define MODIFIED(s) filetime((s).st_mtim.tv_sec, (s).st_mtim.tv_nsec)
#endif

static int64_t created(const Handle *h, const struct stat *s) {
#if defined(__APPLE__)
    (void)h;
    return filetime(s->st_birthtimespec.tv_sec, s->st_birthtimespec.tv_nsec);
#else
    struct statx x;
    (void)s;
    int r = h->fd >= 0 ? statx(h->fd, "", AT_EMPTY_PATH, STATX_BTIME, &x) : statx(h->parent, h->name, AT_SYMLINK_NOFOLLOW, STATX_BTIME, &x);
    return !r && (x.stx_mask & STATX_BTIME) ? filetime(x.stx_btime.tv_sec, x.stx_btime.tv_nsec) : 0;
#endif
}

static int64_t attributes(const struct stat *s, bool foreign) {
    if (S_ISDIR(s->st_mode)) return ATTR_DIR | (foreign ? ATTR_REPARSE : 0);
    if (S_ISREG(s->st_mode)) return 0x20;
    // Sockets, pipes and devices count as something Drain does not cross.
    return ATTR_REPARSE | (S_ISLNK(s->st_mode) ? ATTR_SYMLINK : 0);
}

// volume, id, created, modified, size, allocated, links, attributes.
int32_t drain_fs_info(uint64_t raw, int64_t *out, size_t n) {
    const Handle *h = (const Handle *)(uintptr_t)raw;
    struct stat s;
    if (!h || n < 8) return 123;
    if (!now(h, &s)) return last();
    out[0] = volume_of(h->fd >= 0 ? h->fd : h->parent, "/", s.st_dev);
    out[1] = (int64_t)s.st_ino;
    out[2] = created(h, &s);
    out[3] = MODIFIED(s);
    out[4] = S_ISDIR(s.st_mode) ? 0 : s.st_size;
    out[5] = (int64_t)s.st_blocks * 512;
    out[6] = S_ISDIR(s.st_mode) ? 1 : (int64_t)s.st_nlink;
    out[7] = attributes(&s, h->foreign);
    return 0;
}

static bool path_of(int fd, char *out) {
#if defined(__APPLE__)
    char p[MAXPATHLEN];
    if (fcntl(fd, F_GETPATH, p) < 0) return false;
    if (strlen(p) >= PATH_CAP) { errno = ENAMETOOLONG; return false; }
    strcpy(out, p);
#else
    char link[64];
    struct stat s;
    // A deleted folder still has a descriptor, and its path ends in " (deleted)".
    if (fstat(fd, &s)) return false;
    if (!s.st_nlink) { errno = ENOENT; return false; }
    snprintf(link, sizeof link, "/proc/self/fd/%d", fd);
    ssize_t n = readlink(link, out, PATH_CAP - 1);
    if (n < 0) return false;
    if (n >= PATH_CAP - 1) { errno = ENAMETOOLONG; return false; }
    out[n] = 0;
#endif
    return out[0] == '/';
}

// Real path of the open object, with links resolved.
int32_t drain_fs_final_path(uint64_t raw, uint8_t *out, size_t cap, uint64_t *used) {
    const Handle *h = (const Handle *)(uintptr_t)raw;
    char p[PATH_CAP + 1100];
    *used = 0;
    if (!h) return 123;
    errno = 0;
    if (!path_of(h->fd >= 0 ? h->fd : h->parent, p)) return last();
    if (h->fd < 0) {
        if (strcmp(p, "/")) strcat(p, "/");
        strcat(p, h->name);
    }
    size_t n = strlen(p);
    if (n > cap) return 206;
    memcpy(out, p, n);
    *used = n;
    return 0;
}

static bool utf8(const uint8_t *s, size_t n) {
    for (size_t i = 0; i < n;) {
        uint8_t c = s[i];
        size_t more = c < 0x80 ? 0 : c >= 0xC2 && c < 0xE0 ? 1 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : 9;
        if (more == 9 || i + more >= n + (more == 0)) return false;
        for (size_t k = 1; k <= more; k++) if ((s[i + k] & 0xC0) != 0x80) return false;
        if ((c == 0xE0 && s[i + 1] < 0xA0) || (c == 0xED && s[i + 1] > 0x9F) || (c == 0xF0 && s[i + 1] < 0x90) || (c == 0xF4 && s[i + 1] > 0x8F)) return false;
        i += more + 1;
    }
    return true;
}

// Same records as on Windows: 48 bytes plus the name, aligned to 8.
int32_t drain_fs_list(uint64_t raw, uint32_t restart, uint8_t *out, size_t cap, uint64_t *used) {
    Handle *h = (Handle *)(uintptr_t)raw;
    *used = 0;
    if (!h || h->fd < 0) return 3;
    if (restart) {
        if (h->dir) closedir(h->dir);
        // Its own descriptor, so that the position does not depend on who else lists.
        int fd = openat(h->fd, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if (fd < 0) { h->dir = NULL; return last(); }
        h->dir = fdopendir(fd);
        if (!h->dir) { int32_t code = last(); close(fd); return code; }
    }
    if (!h->dir) return 123;
    size_t at = 0;
    while (at + 48 + 1024 + 8 <= cap) {
        errno = 0;
        const struct dirent *e = readdir(h->dir);
        if (!e) {
            if (errno) return last();
            break;
        }
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        struct stat s;
        if (fstatat(h->fd, e->d_name, &s, AT_SYMLINK_NOFOLLOW)) {
            if (errno == ENOENT) continue;
            return last();
        }
        size_t n = strlen(e->d_name);
        if (n > 1024) return 206;
        uint32_t size = (uint32_t)((48 + n + 7) & ~(size_t)7);
        uint32_t head[2] = { size, (uint32_t)attributes(&s, s.st_dev != h->dev) }, tail[2] = { (uint32_t)n, utf8((const uint8_t *)e->d_name, n) ? 0 : 1 };
        int64_t body[4] = { S_ISDIR(s.st_mode) ? 0 : s.st_size, (int64_t)s.st_blocks * 512, MODIFIED(s), (int64_t)s.st_ino };
        memcpy(out + at, head, 8);
        memcpy(out + at + 8, body, 32);
        memcpy(out + at + 40, tail, 8);
        memcpy(out + at + 48, e->d_name, n);
        at += size;
    }
    *used = at;
    return at ? 0 : NO_MORE;
}

static int rename_new(int from, const char *old, int to, const char *name) {
#if defined(__APPLE__)
    return renameatx_np(from, old, to, name, RENAME_EXCL);
#else
    return (int)syscall(SYS_renameat2, from, old, to, name, RENAME_NOREPLACE);
#endif
}

static bool still_there(int at, const char *name, const Handle *h) {
    struct stat s;
    return !fstatat(at, name, &s, AT_SYMLINK_NOFOLLOW) && same(h, &s);
}

// Moves the object into `target` with that name. Never replaces.
int32_t drain_fs_move_into(uint64_t source, uint64_t target, const uint8_t *name, size_t len) {
    const Handle *h = (const Handle *)(uintptr_t)source, *into = (const Handle *)(uintptr_t)target;
    char n[1024];
    if (!h || !into || h->parent < 0 || into->fd < 0 || !text(name, len, n, sizeof n) || !simple_name(n)) return 123;
    if (!still_there(h->parent, h->name, h)) return 2;
    if (rename_new(h->parent, h->name, into->fd, n)) return last();
    if (!still_there(into->fd, n, h)) {
        // Somebody swapped the name in between: what was moved goes back.
        (void)rename_new(into->fd, n, h->parent, h->name);
        return 2;
    }
    (void)fsync(into->fd);
    return 0;
}

// Deletes the object itself, never what a link points to. Only the quarantine purge uses it.
int32_t drain_fs_delete(uint64_t raw) {
    const Handle *h = (const Handle *)(uintptr_t)raw;
    if (!h || h->parent < 0) return 123;
    if (!still_there(h->parent, h->name, h)) return 2;
    int flags = h->fd >= 0 ? AT_REMOVEDIR : 0;
    if (!unlinkat(h->parent, h->name, flags)) return 0;
    int e = errno;
    struct stat up;
    // Go leaves its modules read-only, and a folder like that does not let go of what it holds.
    if (e != EACCES || fstat(h->parent, &up) || (up.st_mode & S_IWUSR)) return code_of(e);
    if (fchmod(h->parent, (up.st_mode & 07777) | S_IRWXU)) return last();
    return unlinkat(h->parent, h->name, flags) ? last() : 0;
}

// Takes the lock of a file without waiting. 33 if another process holds it.
int32_t drain_fs_lock(const uint8_t *path, size_t len, uint64_t *out) {
    char p[PATH_CAP];
    struct stat s;
    *out = 0;
    if (!absolute(path, len, p)) return 123;
    int fd = open(p, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return last();
    int32_t code = fstat(fd, &s) ? last() : !S_ISREG(s.st_mode) ? 123 : flock(fd, LOCK_EX | LOCK_NB) ? last() : 0;
    Handle *h = code ? NULL : calloc(1, sizeof *h);
    if (!h) { close(fd); return code ? code : 10000 + ENOMEM; }
    h->fd = fd;
    h->parent = -1;
    h->dev = s.st_dev;
    h->ino = s.st_ino;
    *out = (uint64_t)(uintptr_t)h;
    return 0;
}

static bool usable(const char *p) {
    struct statfs v;
    if (statfs(p, &v)) return false;
#if defined(__APPLE__)
    return (v.f_flags & MNT_LOCAL) && !(v.f_flags & MNT_RDONLY) && (!strcmp(v.f_fstypename, "apfs") || !strcmp(v.f_fstypename, "hfs"));
#else
    // ext2/3/4, btrfs, xfs, f2fs, zfs and bcachefs.
    static const uint32_t good[] = { 0xEF53, 0x9123683E, 0x58465342, 0xF2F52010, 0x2FC12FC1, 0xCA451A4E };
    for (size_t i = 0; i < sizeof good / sizeof *good; i++) if ((uint32_t)v.f_type == good[i]) return true;
    return false;
#endif
}

// Root of the volume, its number and whether it is a local disk with a format Drain knows.
int32_t drain_fs_volume(const uint8_t *path, size_t len, uint8_t *out, size_t cap, uint64_t *used, uint32_t *serial, uint32_t *local) {
    char p[PATH_CAP], up[PATH_CAP];
    struct stat s, t;
    *used = 0; *serial = 0; *local = 0;
    if (!absolute(path, len, p)) return 123;
    // The path may no longer exist: the volume is the one of what is left of it.
    while (lstat(p, &s)) {
        if ((errno != ENOENT && errno != ENOTDIR) || !strcmp(p, "/")) return last();
        char *cut = strrchr(p, '/');
        cut[cut == p] = 0;
    }
    *serial = volume_of(-1, p, s.st_dev);
    *local = usable(p);
#if defined(__APPLE__)
    struct statfs v;
    (void)up; (void)t;
    if (statfs(p, &v)) return last();
    strncpy(p, v.f_mntonname, sizeof p - 1);
    p[sizeof p - 1] = 0;
#else
    while (strcmp(p, "/")) {
        strcpy(up, p);
        char *cut = strrchr(up, '/');
        cut[cut == up] = 0;
        if (lstat(up, &t) || t.st_dev != s.st_dev) break;
        strcpy(p, up);
    }
#endif
    size_t n = strlen(p);
    if (n > cap) return 206;
    memcpy(out, p, n);
    *used = n;
    return 0;
}

int32_t drain_fs_space(const uint8_t *path, size_t len, uint64_t *available, uint64_t *total) {
    char p[PATH_CAP];
    struct statvfs v;
    *available = 0; *total = 0;
    if (!absolute(path, len, p)) return 123;
    if (statvfs(p, &v)) return last();
    *available = (uint64_t)v.f_bavail * v.f_frsize;
    *total = (uint64_t)v.f_blocks * v.f_frsize;
    return 0;
}

// 1 if the folder belongs to this user.
int32_t drain_fs_owned(uint64_t raw) {
    const Handle *h = (const Handle *)(uintptr_t)raw;
    struct stat s;
    return h && now(h, &s) && s.st_uid == geteuid();
}

// `exclusive`: only this user gets in.
int32_t drain_fs_mkdir(const uint8_t *path, size_t len, uint32_t exclusive) {
    char p[PATH_CAP];
    if (!absolute(path, len, p)) return 123;
    return mkdir(p, exclusive ? 0700 : 0777) ? last() : 0;
}

// Removes a folder only if it is empty.
int32_t drain_fs_rmdir(const uint8_t *path, size_t len) {
    char p[PATH_CAP];
    if (!absolute(path, len, p)) return 123;
    return rmdir(p) ? last() : 0;
}

// Writes a whole file of its own and waits until it reaches the disk before returning.
int32_t drain_fs_save(const uint8_t *path, size_t len, const uint8_t *data, size_t size) {
    char p[PATH_CAP], tmp[PATH_CAP + 8];
    if (!absolute(path, len, p)) return 123;
    snprintf(tmp, sizeof tmp, "%s.tmp", p);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (fd < 0) return last();
    int32_t code = 0;
    for (size_t at = 0; at < size;) {
        ssize_t n = write(fd, data + at, size - at);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) { code = last(); break; }
        at += (size_t)n;
    }
    if (!code && fsync(fd)) code = last();
    if (close(fd) && !code) code = last();
    if (!code && rename(tmp, p)) code = last();
    if (code) { (void)unlink(tmp); return code; }
    char *cut = strrchr(p, '/');
    cut[cut == p] = 0;
    int dir = open(p, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (dir >= 0) { (void)fsync(dir); close(dir); }
    return 0;
}

// Terminals here need no permission for colors.
int32_t drain_fs_colors(int32_t fd) {
    (void)fd;
    return 1;
}
