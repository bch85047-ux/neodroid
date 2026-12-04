// NeoDroid P2-C：把已验证可用的 busybox 动态链接 loader 包成可调库。
// 用宏重定义把 loader3.c 的 main/openat/fopen/syscall 适配到 iOS 沙箱 + rootfs。

#define _GNU_SOURCE
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <errno.h>

static const char *g_nd_rootfs = "/tmp";
static const char *g_nd_tmp = "/tmp";
static const char *g_nd_docs = "/tmp";

long neo_syscall(long nr, ...);
int neodroid_guest_main_c(int argc, char **argv);

void NeoGuestSetPaths(const char *rootfs, const char *tmp, const char *docs) {
    if (rootfs) g_nd_rootfs = rootfs;
    if (tmp) g_nd_tmp = tmp;
    if (docs) g_nd_docs = docs;
}

static void nd_translate(const char *in, char *out, size_t cap) {
    if (!in) { if (cap) out[0] = 0; return; }
    if (strncmp(in, "/tmp/", 5) == 0 || strcmp(in, "/tmp") == 0)
        snprintf(out, cap, "%s%s", g_nd_tmp, in + 4);
    else if (strncmp(in, "/data/", 6) == 0 || strcmp(in, "/data") == 0)
        snprintf(out, cap, "%s%s", g_nd_docs, in + 5);
    else if (in[0] == '/')
        snprintf(out, cap, "%s%s", g_nd_rootfs, in);
    else
        snprintf(out, cap, "%s/%s", g_nd_rootfs, in);
}

static DIR *g_nd_dir[1024];
static long g_nd_dirpos[1024];

struct nd_dirent64 {
    unsigned long long d_ino;
    long long d_off;
    unsigned short d_reclen;
    unsigned char d_type;
    char d_name[];
};

static int neo_openat(int dirfd, const char *path, int flags, ...) {
    char buf[1024];
    nd_translate(path, buf, sizeof buf);
    va_list ap;
    va_start(ap, flags);
    mode_t mode = (mode_t)va_arg(ap, int);
    va_end(ap);
    return openat(dirfd, buf, flags, mode);
}

static FILE *neo_fopen(const char *path, const char *mode) {
    char buf[1024];
    nd_translate(path, buf, sizeof buf);
    return fopen(buf, mode);
}

static int neo_fstatat(int dirfd, const char *path, struct stat *st, int flags) {
    char buf[1024];
    nd_translate(path, buf, sizeof buf);
    return fstatat(dirfd, buf, st, flags);
}

static long neo_getdents64(int fd, void *buf, size_t count) {
    int slot = fd;
    if (slot < 0 || slot >= 1024) return -9;
    if (!g_nd_dir[slot]) {
        int dupfd = dup(fd);
        if (dupfd < 0) return -errno;
        g_nd_dir[slot] = fdopendir(dupfd);
        g_nd_dirpos[slot] = 0;
        if (!g_nd_dir[slot]) { close(dupfd); return -errno; }
    }
    rewinddir(g_nd_dir[slot]);
    struct dirent *e;
    long skip = 0;
    while ((e = readdir(g_nd_dir[slot])) && skip < g_nd_dirpos[slot]) skip++;
    char *out = (char*)(buf);
    size_t used = 0;
    while ((e = readdir(g_nd_dir[slot])) != NULL) {
        size_t namelen = strlen(e->d_name);
        size_t reclen = (19 + namelen + 1 + 7) & ~(size_t)7;
        if (used + reclen > count) break;
        struct nd_dirent64 *de = (struct nd_dirent64 *)(out + used);
        de->d_ino = e->d_ino ? e->d_ino : 1;
        de->d_off = g_nd_dirpos[slot] + 1;
        de->d_reclen = (unsigned short)reclen;
        de->d_type = e->d_type;
        memcpy(de->d_name, e->d_name, namelen + 1);
        used += reclen;
        g_nd_dirpos[slot]++;
    }
    return (long)used;
}

#define main neodroid_guest_main_c
#define openat neo_openat
#define fopen neo_fopen
#define fstatat neo_fstatat
#define syscall neo_syscall
#include "../../pocs/loader3.c"
#undef main
#undef openat
#undef fopen
#undef fstatat
#undef syscall

long neo_syscall(long nr, ...) {
    va_list ap;
    va_start(ap, nr);
    long a0 = va_arg(ap, long);
    long a1 = va_arg(ap, long);
    long a2 = va_arg(ap, long);
    va_end(ap);
#if defined(SYS_getdents64)
    if (nr == SYS_getdents64) return neo_getdents64((int)a0, (void *)a1, (size_t)a2);
#else
    if (nr == 61) return neo_getdents64((int)a0, (void *)a1, (size_t)a2);
#endif
    return -38;
}

int NeoGuestRun(const char *rootfs, const char *tmp, const char *docs,
                const char *program, char **argv, int argc,
                char *out, int outcap) {
    NeoGuestSetPaths(rootfs, tmp, docs);
    if (out && outcap > 0) out[0] = 0;

    int rc = neodroid_guest_main_c(argc, argv);

    if (out && outcap > 0) {
        size_t n = g_out_len < (size_t)(outcap - 1) ? g_out_len : (size_t)(outcap - 1);
        memcpy(out, g_out, n);
        out[n] = 0;
    }
    return rc;
}
