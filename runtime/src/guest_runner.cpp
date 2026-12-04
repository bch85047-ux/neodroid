#include "neodroid_guest.h"

#include <cerrno>
#include <csetjmp>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#include <dirent.h>
#include <fcntl.h>
#include <pthread.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/uio.h>
#include <unistd.h>

#if !defined(__APPLE__)
#include <sys/syscall.h>
#endif

extern "C" void neodroid_trampoline(void);
extern "C" long neodroid_host_syscall(long nr, long a0, long a1, long a2, long a3, long a4, long a5);

namespace neodroid {

namespace {

std::jmp_buf g_exit_jmp;
long g_exit_code = 0;
std::string g_output;
int g_patched = 0;

std::string g_rootfs = "/tmp";
std::string g_tmp = "/tmp";
std::string g_docs = "/tmp";

int g_fdmap[1024];
bool g_fdmap_ready = false;

struct DirState { DIR *dir = nullptr; long pos = 0; };
DirState g_dirs[1024];

uint64_t g_brk = 0, g_brk_end = 0;

// iOS arm64 用户空间地址从 0x100000000 开始，0x40000000 以下不可映射。
// 因此 guest 的地址空间必须放在 0x40000000 及以上。
constexpr uint64_t kGuestMainBase = 0x50000000ull;
constexpr uint64_t kGuestInterpBase = 0x54000000ull;
constexpr uint64_t kGuestStackBase = 0x60000000ull;
constexpr uint64_t kGuestBrkBase = 0x70000000ull;
// 动态模块（.so）依次分配的区域
constexpr uint64_t kGuestModBase = 0x80000000ull;
constexpr uint64_t kGuestModStride = 0x2000000ull;  // 32MB per module
constexpr int kGuestMaxMods = 32;

constexpr uint64_t kPoolBase = 0x40000000ull;
constexpr uint64_t kPoolSize = 16ull << 20;
uint64_t g_pool_next = kPoolBase;

constexpr uint64_t kDynBase = 0x42000000ull;
constexpr uint64_t kDynLimit = 0x48000000ull;
uint64_t g_dyn_cursor = kDynBase;
int g_mod_index = 0;

void ensure_fdmap() {
    if (!g_fdmap_ready) {
        for (int i = 0; i < 1024; ++i) { g_fdmap[i] = -1; g_dirs[i].dir = nullptr; g_dirs[i].pos = 0; }
        g_fdmap_ready = true;
    }
}

void out_append(const char *p, std::size_t n) { g_output.append(p, n); }

int host_fd_for(long guest_fd) {
    if (guest_fd < 0 || guest_fd >= 1024) return -1;
    if (guest_fd < 3) return static_cast<int>(guest_fd);
    return g_fdmap[guest_fd];
}

std::string translate_path(const char *guest_path) {
    if (guest_path == nullptr) return std::string();
    std::string p(guest_path);
    if (p.rfind("/tmp", 0) == 0 && (p.size() == 4 || p[4] == '/'))
        return g_tmp + p.substr(4);
    if (p.rfind("/data", 0) == 0 && (p.size() == 5 || p[5] == '/'))
        return g_docs + p.substr(5);
    if (p.empty()) return g_rootfs;
    if (p[0] == '/') return g_rootfs + p;
    return g_rootfs + "/" + p;
}

uint32_t em_movz(int rd, uint16_t i) { return 0xD2800000u | (uint32_t(i) << 5) | uint32_t(rd); }
uint32_t em_movk16(int rd, uint16_t i) { return 0xF2A00000u | (uint32_t(i) << 5) | uint32_t(rd); }
uint32_t em_movk32(int rd, uint16_t i) { return 0xF2C00000u | (uint32_t(i) << 5) | uint32_t(rd); }
uint32_t em_movk48(int rd, uint16_t i) { return 0xF2E00000u | (uint32_t(i) << 5) | uint32_t(rd); }
uint32_t em_br(int rn) { return 0xD61F0000u | (uint32_t(rn) << 5); }
uint32_t em_b(uint32_t from, uint32_t to) {
    int32_t off = static_cast<int32_t>(to - from) >> 2;
    return 0x14000000u | (uint32_t(off) & 0x03FFFFFFu);
}
void emit_mov_imm(uint32_t **p, int rd, uint64_t v) {
    *(*p)++ = em_movz(rd, uint16_t(v));
    *(*p)++ = em_movk16(rd, uint16_t(v >> 16));
    *(*p)++ = em_movk32(rd, uint16_t(v >> 32));
    *(*p)++ = em_movk48(rd, uint16_t(v >> 48));
}

uint32_t *patch_range(uint64_t lo, uint64_t hi, uint32_t *pool) {
    for (uint64_t a = lo & ~3ull; a + 4 <= hi; a += 4) {
        auto *w = reinterpret_cast<uint32_t *>(uintptr_t(a));
        if (*w == 0xD4000001u) {
            uint32_t *t = pool;
            emit_mov_imm(&pool, 16, a + 4);
            emit_mov_imm(&pool, 17, uint64_t(uintptr_t(neodroid_trampoline)));
            *pool++ = em_br(17);
            *w = em_b(uint32_t(a), uint32_t(uintptr_t(t)));
            g_patched++;
        }
    }
    return pool;
}

uint64_t guest_mmap(uint64_t addr, uint64_t len, int prot, int flags, int hfd, uint64_t off) {
    const uint64_t page = 4096;
    len = (len + page - 1) & ~(page - 1);
    const bool fixed = (flags & MAP_FIXED) != 0;
    if (!fixed) {
        if (addr == 0) {
            addr = g_dyn_cursor;
            if (addr + len > kDynLimit) return uint64_t(-12);
            g_dyn_cursor += len + 0x10000;
        } else {
            addr &= ~(page - 1);
        }
    }
    void *r;
    if (hfd >= 0) {
        r = mmap(reinterpret_cast<void *>(addr), len, prot,
                 (fixed ? MAP_FIXED : 0) | MAP_PRIVATE, hfd, static_cast<off_t>(off));
        if (r == MAP_FAILED && !fixed) {
            r = mmap(reinterpret_cast<void *>(addr), len, prot | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
            if (r != MAP_FAILED) {
                if (pread(hfd, r, len, static_cast<off_t>(off)) < 0) { /* ignore */ }
                if (!(prot & PROT_WRITE)) mprotect(r, len, prot);
            }
        }
    } else {
        r = mmap(reinterpret_cast<void *>(addr), len, prot,
                 MAP_PRIVATE | MAP_ANONYMOUS | (fixed ? MAP_FIXED : 0), -1, 0);
    }
    if (r == MAP_FAILED) return uint64_t(-errno);
    if ((prot & PROT_EXEC) && hfd >= 0) {
        // 临时加写权限以注入 thunk，随后还原为调用方要求的权限
        mprotect(r, len, prot | PROT_WRITE);
        uint32_t *end = patch_range(uint64_t(uintptr_t(r)), uint64_t(uintptr_t(r)) + len,
                                    reinterpret_cast<uint32_t *>(uintptr_t(g_pool_next)));
        g_pool_next = uint64_t(uintptr_t(end));
        mprotect(r, len, prot);
    }
    return uint64_t(uintptr_t(r));
}

// Linux AArch64 struct stat
struct LinuxStat {
    uint64_t st_dev, st_ino;
    uint32_t st_mode, st_nlink, st_uid, st_gid;
    uint64_t st_rdev, __pad1;
    int64_t st_size;
    int32_t st_blksize, __pad2;
    int64_t st_blocks;
    int64_t atime_s; uint64_t atime_ns;
    int64_t mtime_s; uint64_t mtime_ns;
    int64_t ctime_s; uint64_t ctime_ns;
    uint32_t __u4, __u5;
};

void fill_stat(const struct stat &s, LinuxStat &o) {
    std::memset(&o, 0, sizeof(o));
    o.st_dev = uint64_t(s.st_dev);
    o.st_ino = uint64_t(s.st_ino);
    o.st_mode = uint32_t(s.st_mode);
    o.st_nlink = uint32_t(s.st_nlink);
    o.st_uid = uint32_t(s.st_uid);
    o.st_gid = uint32_t(s.st_gid);
    o.st_rdev = uint64_t(s.st_rdev);
    o.st_size = int64_t(s.st_size);
    o.st_blksize = 4096;
    o.st_blocks = int64_t(s.st_blocks);
#if defined(__APPLE__)
    o.atime_s = s.st_atimespec.tv_sec; o.atime_ns = uint64_t(s.st_atimespec.tv_nsec);
    o.mtime_s = s.st_mtimespec.tv_sec; o.mtime_ns = uint64_t(s.st_mtimespec.tv_nsec);
    o.ctime_s = s.st_ctimespec.tv_sec; o.ctime_ns = uint64_t(s.st_ctimespec.tv_nsec);
#else
    o.atime_s = s.st_atim.tv_sec; o.atime_ns = uint64_t(s.st_atim.tv_nsec);
    o.mtime_s = s.st_mtim.tv_sec; o.mtime_ns = uint64_t(s.st_mtim.tv_nsec);
    o.ctime_s = s.st_ctim.tv_sec; o.ctime_ns = uint64_t(s.st_ctim.tv_nsec);
#endif
}

// 生成 Linux dirent64
struct LinuxDirent64 {
    uint64_t d_ino;
    int64_t d_off;
    uint16_t d_reclen;
    uint8_t d_type;
    char d_name[1];
};

long getdents64_emulated(long gf, void *buf, std::size_t count) {
    DirState &st = g_dirs[gf];
    if (st.dir == nullptr) {
        int hfd = host_fd_for(gf);
        if (hfd < 0) return -9;
        int dupfd = dup(hfd);
        if (dupfd < 0) return -errno;
        st.dir = fdopendir(dupfd);
        if (st.dir == nullptr) { close(dupfd); return -errno; }
        st.pos = 0;
    }
    rewinddir(st.dir);
    long skipped = 0;
    struct dirent *e = nullptr;
    while ((e = readdir(st.dir)) != nullptr && skipped < st.pos) skipped++;

    auto *out = reinterpret_cast<char *>(buf);
    std::size_t used = 0;
    while ((e = readdir(st.dir)) != nullptr) {
        const std::size_t namelen = std::strlen(e->d_name);
        const std::size_t reclen = (19 + namelen + 1 + 7) & ~std::size_t(7);
        if (used + reclen > count) break;
        auto *d = reinterpret_cast<LinuxDirent64 *>(out + used);
        d->d_ino = uint64_t(e->d_ino ? e->d_ino : 1);
        d->d_off = int64_t(st.pos + 1);
        d->d_reclen = uint16_t(reclen);
        d->d_type = e->d_type;
        std::memcpy(d->d_name, e->d_name, namelen + 1);
        used += reclen;
        st.pos++;
    }
    return static_cast<long>(used);
}

struct Ehdr64 {
    unsigned char ident[16];
    uint16_t type, machine;
    uint32_t version;
    uint64_t entry, phoff, shoff;
    uint32_t flags;
    uint16_t ehsize, phentsize, phnum;
};
struct Phdr64 {
    uint32_t type, flags;
    uint64_t offset, vaddr, paddr, filesz, memsz, align;
};
struct Dyn64 { int64_t tag; uint64_t val; };
struct Sym64 {
    uint32_t st_name;
    uint8_t  st_info;
    uint8_t  st_other;
    uint16_t st_shndx;
    uint64_t st_value;
    uint64_t st_size;
};

struct Mod { uint64_t base = 0, bias = 0, entry = 0; };

uint64_t align_up(uint64_t v) { return (v + 4095) & ~uint64_t(4095); }

bool load_module(const std::vector<std::byte> &img, uint64_t given_base, bool is_interp, Mod &out) {
    if (img.size() < sizeof(Ehdr64)) return false;
    const auto *eh = reinterpret_cast<const Ehdr64 *>(img.data());
    if (eh->ident[0] != 0x7f || eh->machine != 183) return false;
    const auto *ph = reinterpret_cast<const Phdr64 *>(img.data() + eh->phoff);

    uint64_t lo = ~0ull, hi = 0;
    for (uint16_t i = 0; i < eh->phnum; ++i) {
        if (ph[i].type != 1) continue;
        if (ph[i].vaddr < lo) lo = ph[i].vaddr;
        if (ph[i].vaddr + ph[i].memsz > hi) hi = ph[i].vaddr + ph[i].memsz;
    }
    if (hi <= lo) return false;
    lo &= ~uint64_t(4095);
    hi = align_up(hi);

    // iOS arm64 用户空间从 0x100000000 起，低地址不可映射。
    // 所有 guest 模块必须显式映射到我们规划的高地址区。
    const bool is_pie = (eh->type == 3);
    uint64_t base = given_base;
    if (is_pie) {
        // PIE 模块按加载顺序分配独立区域
        base = kGuestModBase + uint64_t(g_mod_index) * kGuestModStride;
        g_mod_index++;
    }
    const uint64_t bias = base - lo;
    const uint64_t span = hi - lo;
    const uint64_t arena = 1ull << 20;

    // iOS arm64 用户空间从 0x100000000 起，低地址不可映射。
    // 所有 guest 模块必须显式映射到我们规划的高地址区。
    int mmap_flags = MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED;
    void* mapped_addr = mmap(reinterpret_cast<void *>(base), span + arena, PROT_READ | PROT_WRITE,
             mmap_flags, -1, 0);
    fprintf(stderr, "[dbg] mmap returned: addr=0x%llx\n", (unsigned long long)mapped_addr);
    if (mapped_addr == MAP_FAILED) {
        fprintf(stderr, "[dbg] mmap FAILED: errno=%d\n", errno);
        return false;
    }
    fprintf(stderr, "[dbg] mmap ok addr=0x%llx is_pie=%d span=0x%llx lo=0x%llx\n", 
            (unsigned long long)mapped_addr, is_pie, (unsigned long long)span, (unsigned long long)lo);

    // 固定地址映射，必须校验实际地址与请求一致
    const uint64_t actual_base = reinterpret_cast<uint64_t>(mapped_addr);
    if (actual_base != base) {
        fprintf(stderr, "[dbg] mmap 地址不符: 请求 0x%llx 实际 0x%llx\n",
                (unsigned long long)base, (unsigned long long)actual_base);
        return false;
    }
    const uint64_t final_base = base;
    const uint64_t final_bias = base - lo;

    for (uint16_t i = 0; i < eh->phnum; ++i) {
        if (ph[i].type != 1) continue;
        if (ph[i].offset + ph[i].filesz > img.size()) return false;
        auto *dst = reinterpret_cast<void *>(uintptr_t(ph[i].vaddr + final_bias));
        std::memcpy(dst, img.data() + ph[i].offset, std::size_t(ph[i].filesz));
        if (ph[i].memsz > ph[i].filesz)
            std::memset(reinterpret_cast<char *>(dst) + ph[i].filesz, 0,
                        std::size_t(ph[i].memsz - ph[i].filesz));
    }

    if (eh->type == 3) {
        uint64_t dyn_va = 0, dyn_sz = 0;
        for (uint16_t i = 0; i < eh->phnum; ++i)
            if (ph[i].type == 2) { dyn_va = ph[i].vaddr; dyn_sz = ph[i].memsz; }
        if (dyn_va) {
            auto *dyn = reinterpret_cast<Dyn64 *>(uintptr_t(dyn_va + final_bias));
            long rela = 0, relasz = 0, relaent = 24, symtab = 0;
            for (long i = 0; i < long(dyn_sz / sizeof(Dyn64)); ++i) {
                if (dyn[i].tag == 0) break;
                if (dyn[i].tag == 6) symtab = long(dyn[i].val);          // DT_SYMTAB
                else if (dyn[i].tag == 7) rela = long(dyn[i].val);
                else if (dyn[i].tag == 8) relasz = long(dyn[i].val);
                else if (dyn[i].tag == 9) relaent = long(dyn[i].val);
            }
            if (rela && relasz && relaent) {
                fprintf(stderr, "[dbg] rela=0x%llx size=0x%llx ent=%ld symtab=0x%llx\n",
                        (unsigned long long)rela, (unsigned long long)relasz, relaent,
                        (unsigned long long)symtab);
                auto *r = reinterpret_cast<uint64_t *>(uintptr_t(rela + final_bias));
                int rel_count = 0, glob_count = 0, jump_count = 0, other_count = 0;
                for (long i = 0; i < relasz / relaent; ++i) {
                    const uint64_t info = r[i * 3 + 1];
                    const uint32_t rtype = uint32_t(info & 0xffffffffull);
                    const uint64_t off = r[i * 3];
                    const uint64_t addend = r[i * 3 + 2];
                    if (rtype == 1027) {  // R_AARCH64_RELATIVE
                        *reinterpret_cast<uint64_t *>(uintptr_t(off + final_bias)) = final_bias + addend;
                        rel_count++;
                    } else if ((rtype == 1025 || rtype == 1026) && symtab) {
                        // R_AARCH64_GLOB_DAT / R_AARCH64_JUMP_SLOT
                        const uint64_t sym_idx = info >> 32;
                        auto *sym = reinterpret_cast<Sym64 *>(uintptr_t(symtab + final_bias)) + sym_idx;
                        uint64_t value = final_bias + sym->st_value + addend;
                        *reinterpret_cast<uint64_t *>(uintptr_t(off + final_bias)) = value;
                        if (rtype == 1025) glob_count++; else jump_count++;
                    } else {
                        other_count++;
                    }
                }
                fprintf(stderr, "[dbg] relocs: RELATIVE=%d GLOB_DAT=%d JUMP_SLOT=%d other=%d\n",
                        rel_count, glob_count, jump_count, other_count);
            }
        }
    }

    patch_range(final_base, final_base + span, reinterpret_cast<uint32_t *>(uintptr_t(final_base + span + 64)));

    // 可执行段转 RX，thunk 保留区也转 RX
    for (uint16_t i = 0; i < eh->phnum; ++i) {
        if (ph[i].type != 1 || !(ph[i].flags & 1)) continue;
        uint64_t xs = (ph[i].vaddr + final_bias) & ~uint64_t(4095);
        uint64_t xe = (ph[i].vaddr + final_bias + ph[i].memsz + 4095) & ~uint64_t(4095);
        mprotect(reinterpret_cast<void *>(uintptr_t(xs)), std::size_t(xe - xs),
                 PROT_READ | PROT_EXEC);
    }
    {
        uint64_t as = (final_base + span + 64) & ~uint64_t(4095);
        uint64_t ae = align_up(final_base + span + 64) + arena;
        mprotect(reinterpret_cast<void *>(uintptr_t(as)), std::size_t(ae - as),
                 PROT_READ | PROT_EXEC);
    }

    out.base = final_base;
    out.bias = final_bias;
    out.entry = eh->entry + final_bias;
    (void)is_interp;
    return true;
}

bool read_guest_file(const std::string &guest_path, std::vector<std::byte> &out) {
    const std::string host = translate_path(guest_path.c_str());
    FILE *f = std::fopen(host.c_str(), "rb");
    if (!f) return false;
    std::fseek(f, 0, SEEK_END);
    long n = std::ftell(f);
    std::rewind(f);
    if (n <= 0) { std::fclose(f); return false; }
    out.resize(std::size_t(n));
    const bool ok = std::fread(out.data(), 1, std::size_t(n), f) == std::size_t(n);
    std::fclose(f);
    return ok;
}

}  // namespace

void set_rootfs_path(const char *rootfs_dir) { if (rootfs_dir) g_rootfs = rootfs_dir; }
void set_sandbox_paths(const char *tmp_dir, const char *docs_dir) {
    if (tmp_dir) g_tmp = tmp_dir;
    if (docs_dir) g_docs = docs_dir;
    ensure_fdmap();
}

extern "C" long neodroid_host_syscall(long nr, long a0, long a1, long a2,
                                      long a3, long a4, long a5) {
    (void)a4; (void)a5;
    ensure_fdmap();
    static int dbg_n = 0;
    if (dbg_n < 40) { fprintf(stderr, "[sc%02d] nr=%ld a0=0x%lx a1=0x%lx a2=0x%lx\n", dbg_n++, nr, a0, a1, a2); }
    switch (nr) {
    case 64:
        if (a0 == 1 || a0 == 2) { out_append(reinterpret_cast<const char *>(a1), std::size_t(a2)); return a2; }
        { int fd = host_fd_for(a0); if (fd < 0) return -9;
          ssize_t r = ::write(fd, reinterpret_cast<const void *>(a1), std::size_t(a2)); return r < 0 ? -errno : r; }
    case 66: {
        auto *iov = reinterpret_cast<const struct iovec *>(a1);
        long total = 0;
        if (a0 == 1 || a0 == 2) {
            for (long i = 0; i < a2; ++i) { out_append(reinterpret_cast<const char *>(iov[i].iov_base), iov[i].iov_len); total += long(iov[i].iov_len); }
            return total;
        }
        return -9;
    }
    case 65: { int fd = host_fd_for(a0); if (fd < 0) return -9;
        ssize_t r = readv(fd, reinterpret_cast<const struct iovec *>(a1), int(a2)); return r < 0 ? -errno : r; }
    case 63: { int fd = host_fd_for(a0); if (fd < 0) return -9;
        ssize_t r = ::read(fd, reinterpret_cast<void *>(a1), std::size_t(a2)); return r < 0 ? -errno : r; }
    case 67: { int fd = host_fd_for(a0); if (fd < 0) return -9;
        ssize_t r = pread(fd, reinterpret_cast<void *>(a1), std::size_t(a2), off_t(a3)); return r < 0 ? -errno : r; }
    case 56: {
        std::string path = translate_path(reinterpret_cast<const char *>(a1));
        int fd = ::open(path.c_str(), int(a2), mode_t(a3));
        if (fd < 0) return -errno;
        for (int i = 3; i < 1024; ++i) if (g_fdmap[i] == -1) { g_fdmap[i] = fd; return i; }
        ::close(fd); return -24;
    }
    case 57: { int gf = int(a0); if (gf < 3) return 0;
        int fd = g_fdmap[gf]; if (fd < 0) return -9;
        if (g_dirs[gf].dir) { closedir(g_dirs[gf].dir); g_dirs[gf].dir = nullptr; }
        g_fdmap[gf] = -1; return ::close(fd) == 0 ? 0 : -errno; }
    case 62: { int fd = host_fd_for(a0); if (fd < 0) return -9;
        off_t r = ::lseek(fd, off_t(a1), int(a2)); return r < 0 ? -errno : r; }
    case 25: { int fd = host_fd_for(a0); if (fd < 0) return -9;
        long r = fcntl(fd, int(a1), a2); return r < 0 ? -errno : r; }
    case 61: return getdents64_emulated(a0, reinterpret_cast<void *>(a1), std::size_t(a2));
    case 80: { LinuxStat ls{}; struct stat st{};
        int fd = host_fd_for(a0);
        if (fd >= 0 && ::fstat(fd, &st) == 0) fill_stat(st, ls);
        else if (fd >= 0) return -errno;
        std::memcpy(reinterpret_cast<void *>(a1), &ls, sizeof(ls)); return 0; }
    case 79: { std::string p = translate_path(reinterpret_cast<const char *>(a1));
        struct stat st{};
        if (::stat(p.c_str(), &st) != 0) return -errno;
        LinuxStat ls{}; fill_stat(st, ls);
        std::memcpy(reinterpret_cast<void *>(a2), &ls, sizeof(ls)); return 0; }
    case 214: { uint64_t want = uint64_t(a0);
        if (want == 0) return long(g_brk);
        if (want > g_brk_end) {
            uint64_t ne = (want + 4095) & ~uint64_t(4095);
            if (mmap(reinterpret_cast<void *>(g_brk_end), ne - g_brk_end, PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) == MAP_FAILED) return long(g_brk);
            g_brk_end = ne;
        }
        g_brk = want; return long(g_brk); }
    case 222: return long(guest_mmap(uint64_t(a0), uint64_t(a1), int(a2), int(a3),
                                     a4 >= 0 ? host_fd_for(a4) : -1, uint64_t(a5)));
    case 215: return munmap(reinterpret_cast<void *>(a0), std::size_t(a1)) == 0 ? 0 : -errno;
    case 226: return mprotect(reinterpret_cast<void *>(a0), std::size_t(a1), int(a2)) == 0 ? 0 : -errno;
    case 233: return 0;
    case 96: return 43;
    case 99: return 0;
    case 293: return -38;
    case 261: { auto *o = reinterpret_cast<uint64_t *>(a3);
        if (o) { if (int(a1) == 3) { o[0] = 8u << 20; o[1] = 8u << 20; } else { o[0] = 1024; o[1] = 4096; } }
        return 0; }
    case 160: { struct U { char a[65], b[65], c[65], d[65], e[65], f[65]; };
        auto *u = reinterpret_cast<U *>(a0);
        std::memset(u, 0, sizeof(*u));
        std::strcpy(u->a, "Linux"); std::strcpy(u->b, "neodroid");
        std::strcpy(u->c, "6.0.0-neodroid"); std::strcpy(u->d, "#1 NeoDroid");
        std::strcpy(u->e, "aarch64"); std::strcpy(u->f, "(none)"); return 0; }
    case 17: { const char *c = "/"; std::size_t n = 2;
        if (n > std::size_t(a1)) return -34;
        std::memcpy(reinterpret_cast<void *>(a0), c, n); return long(n); }
    case 78: return -2;
    case 134: return 0;
    case 135: return 0;
    case 132: return 0;
    case 124: return 0;
    case 158: return 0;
    case 159: return 0;
    case 173: return 1;
    case 98: { if ((a1 & 0x7f) == 0) { auto *v = reinterpret_cast<uint32_t *>(a0);
            if (v && *v != uint32_t(a2)) return -11; return 0; } return 0; }
    case 278: { auto *p = reinterpret_cast<uint8_t *>(a0);
        for (std::size_t i = 0; i < std::size_t(a1); ++i) p[i] = uint8_t(i * 131u + 17u); return a1; }
    case 172: return 42;
    case 178: return 43;
    case 174: case 175: case 176: case 177: return 0;
    case 113: { struct TS { int64_t s, n; }; struct timespec t{};
        ::clock_gettime(CLOCK_MONOTONIC, &t); TS ts{t.tv_sec, t.tv_nsec};
        std::memcpy(reinterpret_cast<void *>(a1), &ts, sizeof(ts)); return 0; }
    case 169: { struct TV { int64_t s, u; }; struct timeval t{};
        ::gettimeofday(&t, nullptr); TV tv{t.tv_sec, t.tv_usec};
        std::memcpy(reinterpret_cast<void *>(a0), &tv, sizeof(tv)); return 0; }
    case 29: return -25;
    case 48: return -2;
    case 221: return -38;
    case 291: { std::string p = translate_path(reinterpret_cast<const char *>(a1));
        struct stat st{};
        if (::stat(p.c_str(), &st) != 0) return -errno;
        std::memset(reinterpret_cast<void *>(a4), 0, 256);
        auto *b = reinterpret_cast<char *>(a4);
        *reinterpret_cast<uint32_t *>(b + 0) = 0x7ff;
        *reinterpret_cast<uint32_t *>(b + 20) = uint32_t(st.st_uid);
        *reinterpret_cast<uint32_t *>(b + 24) = uint32_t(st.st_gid);
        *reinterpret_cast<uint32_t *>(b + 28) = uint32_t(st.st_nlink);
        *reinterpret_cast<uint32_t *>(b + 32) = uint32_t(st.st_mode);
        *reinterpret_cast<uint64_t *>(b + 40) = uint64_t(st.st_size);
        return 0; }
    case 93:
    case 94: g_exit_code = a0; std::longjmp(g_exit_jmp, 1); return 0;
    default: return -38;
    }
}

GuestRunResult run_guest_program(const std::string &guest_path,
                                 const std::vector<std::string> &argv) {
    GuestRunResult result;
    ensure_fdmap();

    if (mmap(reinterpret_cast<void *>(kPoolBase), kPoolSize, PROT_READ | PROT_WRITE | PROT_EXEC,
             MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) == MAP_FAILED) {
        result.error = "mmap thunk 池失败";
        return result;
    }
    g_pool_next = kPoolBase;

    std::vector<std::byte> main_img;
    if (!read_guest_file(guest_path, main_img)) {
        result.error = "读取 guest 程序失败：" + guest_path;
        return result;
    }

    fprintf(stderr,"[dbg] main img %zu bytes\n", main_img.size());
    Mod main_mod;
    // For PIE (ET_DYN), pass 0 to let kernel choose address; for ET_EXEC, use fixed address
    const auto *eh = reinterpret_cast<const Ehdr64 *>(main_img.data());
    const uint64_t main_base = (eh->type == 3) ? 0 : kGuestMainBase;
    if (!load_module(main_img, main_base, false, main_mod)) {
        result.error = "载入主程序失败";
        return result;
    }

    const auto *ph = reinterpret_cast<const Phdr64 *>(main_img.data() + eh->phoff);
    std::string interp;
    for (uint16_t i = 0; i < eh->phnum; ++i) {
        if (ph[i].type == 3) {  // PT_INTERP
            const char *s = reinterpret_cast<const char *>(main_img.data() + ph[i].offset);
            interp.assign(s, std::strlen(s));
            break;
        }
    }

    fprintf(stderr,"[dbg] main loaded base=0x%llx entry=0x%llx interp=%s\n", (unsigned long long)main_mod.base,(unsigned long long)main_mod.entry, interp.c_str());
    Mod interp_mod;
    interp_mod.entry = main_mod.entry;
    if (!interp.empty()) {
        std::vector<std::byte> interp_img;
        if (!read_guest_file(interp, interp_img)) {
            result.error = "找不到解释器：" + interp;
            return result;
        }
        // Interpreter (ld-musl) is also PIE, pass 0 to let kernel choose address
        if (!load_module(interp_img, 0, true, interp_mod)) {
            result.error = "载入解释器失败";
            return result;
        }
    }

    fprintf(stderr,"[dbg] interp loaded base=0x%llx entry=0x%llx\n", (unsigned long long)interp_mod.base,(unsigned long long)interp_mod.entry);
    if (mmap(reinterpret_cast<void *>(kGuestStackBase), 0x100000,
             PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) == MAP_FAILED) {
        result.error = "mmap 栈失败";
        return result;
    }
    g_brk = g_brk_end = kGuestBrkBase;

    const uint64_t random_slot = kGuestStackBase + 0x1000;
    for (int i = 0; i < 16; ++i) reinterpret_cast<uint8_t *>(random_slot)[i] = uint8_t(i * 37 + 11);
    const uint64_t execfn = random_slot + 64;
    std::strcpy(reinterpret_cast<char *>(execfn), guest_path.c_str());

    // AArch64 栈向下增长：sp 指向栈顶，auxv 之后紧跟 envp/argv/argc。
    // 构建顺序（从栈顶向下）：
    //   sp -> [argc][argv0][argv1]...[NULL][envp0]...[NULL][auxv pairs][AT_NULL]
    // 然后 sp 向下对齐到 16 字节作为最终栈指针。
    const uint64_t stack_top = kGuestStackBase + 0x100000;  // 栈区上界
    uint64_t sp = stack_top;

    // 1) 先算需要的空间，再从下往上放字符串
    //    argv 字符串放在栈低地址区（random_slot 附近）
    std::vector<uint64_t> argv_ptrs;
    argv_ptrs.reserve(argv.size());
    for (std::size_t i = 0; i < argv.size(); ++i) {
        uint64_t slot = random_slot + 128 + uint64_t(i) * 128;
        std::strcpy(reinterpret_cast<char *>(slot), argv[i].c_str());
        argv_ptrs.push_back(slot);
    }

    // 2) 计算向量区大小：argc + argv[] + NULL + envp[] + NULL + auxv
    const uint64_t phdr = main_mod.base + eh->phoff;
    // auxv 项数
    constexpr int kAuxCount = 18;  // 见下方 AUX 宏列表
    const uint64_t vec_words = 1 + argv_ptrs.size() + 1 + 1 + uint64_t(kAuxCount) * 2 + 1;
    sp -= vec_words * 8;
    sp &= ~uint64_t(15);  // 16 字节对齐

    auto *st = reinterpret_cast<uint64_t *>(uintptr_t(sp));
    int idx = 0;
    st[idx++] = argv.size();
    for (uint64_t p : argv_ptrs) st[idx++] = p;
    st[idx++] = 0;  // argv NULL
    st[idx++] = 0;  // envp[0] = NULL (无环境变量)
    st[idx++] = 0;  // envp NULL terminator

#define AUX(t, v) do { st[idx++] = (t); st[idx++] = uint64_t(v); } while (0)
    AUX(3, phdr);            // AT_PHDR
    AUX(4, 56);              // AT_PHENT
    AUX(5, eh->phnum);       // AT_PHNUM
    AUX(6, 4096);            // AT_PAGESZ
    AUX(7, interp_mod.base); // AT_BASE (ld-musl 自身基址)
    AUX(8, 0);               // AT_FLAGS
    AUX(9, main_mod.entry);  // AT_ENTRY
    AUX(11, 0);              // AT_UID
    AUX(12, 0);              // AT_EUID
    AUX(13, 0);              // AT_GID
    AUX(14, 0);              // AT_EGID
    AUX(23, 0);              // AT_SECURE
    AUX(25, random_slot);    // AT_RANDOM
    AUX(16, 0);              // AT_HWCAP
    AUX(17, 100);            // AT_CLKTCK
    AUX(31, execfn);         // AT_EXECFN
    AUX(0, 0);               // AT_NULL
#undef AUX

    g_output.clear();
    g_exit_code = 0;
    g_patched = 0;
    const uint64_t entry = interp.empty() ? main_mod.entry : interp_mod.entry;

    fprintf(stderr,"[dbg] jumping entry=0x%llx sp=0x%llx\n",(unsigned long long)entry,(unsigned long long)sp);
    if (setjmp(g_exit_jmp) == 0) {
        __asm__ volatile(
            "mov x29, #0\n"
            "mov x30, #0\n"
            "mov sp, %0\n"
            "br  %1\n" ::"r"(sp), "r"(entry)
            : "memory");
        result.error = "guest 异常返回宿主";
        return result;
    }

    result.ok = true;
    result.exit_code = int(g_exit_code);
    result.output = g_output;
    result.patched_sites = g_patched;
    return result;
}

GuestRunResult run_guest_elf(const std::vector<std::byte> &elf_image) {
    // 保留 P2-A 入口：写入临时文件再走同一路径（简化实现）
    (void)elf_image;
    GuestRunResult r;
    r.error = "请使用 run_guest_program";
    return r;
}

}  // namespace neodroid