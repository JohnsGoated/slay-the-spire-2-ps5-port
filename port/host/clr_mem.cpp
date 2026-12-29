// .NET's memory inside a PS5 app. An app has 12 GB of direct memory but only 448 MB of the ordinary kind that mmap gives, so
// the link step sends .NET's mmap, mprotect and munmap calls here: one address range is reserved at the start, and pages get
// direct memory when they are first made usable. Execute permission is refused at map time and granted by sceKernelMprotect.
#include <errno.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include "clr_mem.h"
// the system's own calls, under names the link step's renaming leaves alone
extern "C" { void* sys_mmap(void*, size_t, int, int, int, off_t); int sys_munmap(void*, size_t); int sys_madvise(void*, size_t, int); int sys_msync(void*, size_t, int); }

extern "C" {
int32_t sceKernelAllocateDirectMemory(int64_t from, int64_t to, size_t bytes, size_t align, int type, int64_t* start);
int32_t sceKernelReleaseDirectMemory(int64_t start, size_t bytes);
int32_t sceKernelMapDirectMemory(void** at, size_t bytes, int prot, int flags, int64_t start, size_t align);
int64_t sceKernelGetDirectMemorySize(void);
int32_t sceKernelMprotect(const void* at, size_t bytes, int prot);
int32_t sceKernelReserveVirtualRange(void** at, size_t bytes, int flags, size_t align);
int32_t sceKernelMunmap(void* at, size_t bytes);
}
namespace {
const size_t kPage = 0x4000, kArena = 24ull << 30, kPages = kArena / kPage;
const int kFixed = 0x10, kCpuMemory = 12;
uint8_t* base; bool failed;
struct Page { uint32_t mem; uint8_t used, prot; };       // mem: direct memory page number + 1, or 0 while there is none
Page* pages; size_t cursor, inUse, peak; pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
struct Lock { Lock() { pthread_mutex_lock(&mu); } ~Lock() { pthread_mutex_unlock(&mu); } };

void say(const char* f, ...) { static int n; if (__atomic_add_fetch(&n, 1, __ATOMIC_RELAXED) > 60) return; char b[256]; va_list a; va_start(a, f); int k = vsnprintf(b, sizeof b, f, a); va_end(a); if (k > 0) (void)!write(2, b, k < 256 ? k : 255); }

bool start() {
    if (base) return true; if (failed) return false;
    static const uint64_t hints[] = {0x2800000000, 0x3000000000, 0x3800000000, 0x6000000000};
    const size_t table = (kPages * sizeof(Page) + kPage - 1) & ~(kPage - 1);
    for (uint64_t h : hints) {
        void* at = (void*)h; int r = sceKernelReserveVirtualRange(&at, kArena + table, 0, 1 << 16);
        if (r) { say("[clr mem] reserve at %llx: 0x%08x\n", (unsigned long long)h, r); continue; }
        int64_t m; void* t = (uint8_t*)at + kArena;
        if ((r = sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(), table, 1 << 16, kCpuMemory, &m)) || (r = sceKernelMapDirectMemory(&t, table, 3, kFixed, m, kPage))) { say("[clr mem] table: 0x%08x\n", r); break; }
        memset(t, 0, table); pages = (Page*)t; base = (uint8_t*)at; say("[clr mem] %zu GB of addresses at %p\n", kArena >> 30, at); return true;
    }
    failed = true; return false;
}
bool inside(const void* p) { return base && (uint8_t*)p >= base && (uint8_t*)p < base + kArena; }
size_t index(const void* p) { return ((uint8_t*)p - base) / kPage; }

int protectRun(size_t i, size_t n, int prot) {
    int r = 0;
    for (int k = 0; k < 8; k++) { if (!(r = sceKernelMprotect(base + i * kPage, n * kPage, prot))) break; usleep(1000 * (k + 1)); }
    if (r) { say("[clr mem] protect %p +%zx to %d: 0x%08x\n", base + i * kPage, n * kPage, prot, r); return EACCES; }
    for (size_t k = i; k < i + n; k++) pages[k].prot = prot; return 0;
}
// gives pages i..i+n, which have none, zeroed memory that can be read and written
int commit(size_t i, size_t n) {
    while (n) {
        size_t part = n; int64_t m = 0; int r;
        while ((r = sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(), part * kPage, kPage, kCpuMemory, &m)) && part > 1) part = (part + 1) / 2;
        if (r) { say("[clr mem] out of direct memory: 0x%08x, %zu MB in use\n", r, inUse * kPage >> 20); return ENOMEM; }
        void* at = base + i * kPage;
        if ((r = sceKernelMapDirectMemory(&at, part * kPage, 3, kFixed, m, kPage)) || at != base + i * kPage) { say("[clr mem] map %p +%zx: 0x%08x\n", base + i * kPage, part * kPage, r); sceKernelReleaseDirectMemory(m, part * kPage); return ENOMEM; }
        memset(at, 0, part * kPage);
        for (size_t k = 0; k < part; k++) { pages[i + k].mem = (uint32_t)(m / kPage + k) + 1; pages[i + k].prot = 3; }
        i += part; n -= part; inUse += part; if (inUse > peak) peak = inUse;
    }
    return 0;
}
// takes the memory of a range away; its addresses stay reserved
void decommit(size_t i, size_t n) {
    for (size_t end = i + n; i < end;) {
        if (!pages[i].mem) { pages[i++].prot = 0; continue; }
        size_t k = 1; while (i + k < end && pages[i + k].mem) k++;
        void* at = base + i * kPage; int r = sceKernelMunmap(at, k * kPage); if (r) say("[clr mem] unmap %p: 0x%08x\n", at, r);
        if ((r = sceKernelReserveVirtualRange(&at, k * kPage, kFixed, kPage)) || at != base + i * kPage) say("[clr mem] reserve again %p: 0x%08x\n", base + i * kPage, r);
        for (size_t a = i; a < i + k;) { size_t b = 1; while (a + b < i + k && pages[a + b].mem == pages[a].mem + b) b++; sceKernelReleaseDirectMemory((int64_t)(pages[a].mem - 1) * kPage, b * kPage); a += b; }
        for (size_t a = i; a < i + k; a++) { pages[a].mem = 0; pages[a].prot = 0; } inUse -= k; i += k;
    }
}
int protect(size_t i, size_t n, int prot) {
    prot &= 7; if (prot & 6) prot |= 1;
    for (size_t end = i + n; i < end;) {
        size_t k = 1; const Page was = pages[i];
        while (i + k < end && !pages[i + k].mem == !was.mem && pages[i + k].prot == was.prot) k++;
        if (!was.mem && prot) { if (int e = commit(i, k)) return e; if (prot != 3) if (int e = protectRun(i, k, prot)) return e; }
        else if (was.mem && was.prot != prot) { if (int e = protectRun(i, k, prot)) return e; }
        i += k;
    }
    return 0;
}
// n free pages in a row, at `want` if that is given, or anywhere
bool take(size_t n, size_t want, size_t* got) {
    auto freeRun = [&](size_t i) { for (size_t k = 0; k < n; k++) if (pages[i + k].used) return i + k + 1; return (size_t)0; };
    if (want != ~(size_t)0) { if (want + n > kPages || freeRun(want)) return false; *got = want; }
    else {
        size_t i = cursor; bool wrapped = false;
        for (;;) { i = (i + 3) & ~(size_t)3;      // 64 KB steps, which .NET expects
            if (i + n > kPages) { if (wrapped) return false; wrapped = true; i = 0; continue; }
            size_t next = freeRun(i); if (!next) break; i = next; }
        *got = i; cursor = i + n;
    }
    for (size_t k = 0; k < n; k++) pages[*got + k].used = 1; return true;
}
void release(size_t i, size_t n) { decommit(i, n); for (size_t k = 0; k < n; k++) pages[i + k].used = 0; if (i < cursor) cursor = i; }
int fail(int e) { errno = e; return -1; }
}

extern "C" void* clr_mmap(void* at, size_t size, int prot, int flags, int fd, off_t offset) {
    if (!size) { errno = EINVAL; return MAP_FAILED; }
    const bool file = !(flags & MAP_ANON) && fd >= 0;
    if (file && (flags & MAP_SHARED) && (prot & PROT_WRITE)) return sys_mmap(at, size, prot, flags, fd, offset);   // really shared: only the system can do that
    Lock l; if (!start()) return sys_mmap(at, size, prot, flags, fd, offset);
    if ((flags & MAP_FIXED) && !inside(at)) { say("[clr mem] fixed mapping outside, %p\n", at); return sys_mmap(at, size, prot, flags, fd, offset); }
    static int told; if (file && told++ < 0) say("[clr mem] map file %d: %zx bytes at %llx, protection %d flags %x, address %p\n", fd, size, (unsigned long long)offset, prot, flags, at);
    const size_t n = (size + kPage - 1) / kPage; size_t i;
    if (flags & MAP_FIXED) { i = index(at); if (i + n > kPages) { errno = ENOMEM; return MAP_FAILED; } decommit(i, n); for (size_t k = 0; k < n; k++) pages[i + k].used = 1; }
    else if (!(inside(at) && !((uintptr_t)at % kPage) && take(n, index(at), &i)) && !take(n, ~(size_t)0, &i)) { say("[clr mem] no room for %zu MB\n", size >> 20); errno = ENOMEM; return MAP_FAILED; }
    int e = 0;
    if (file) {     // a private or read-only view of a file: its contents are read in
        if (!(e = commit(i, n))) for (size_t done = 0; done < size;) { ssize_t r = pread(fd, base + i * kPage + done, size - done, offset + done); if (r < 0 && errno == EINTR) continue; if (r < 0) e = errno; if (r <= 0) break; done += r; }
        if (!e && (prot & 7) != 3) e = protect(i, n, prot);
    } else if (prot & 7) e = protect(i, n, prot);
    if (e) { say("[clr mem] map %zx bytes, protection %d flags %x file %d at %llx: error %d\n", size, prot, flags, fd, (unsigned long long)offset, e); release(i, n); errno = e; return MAP_FAILED; }
    return base + i * kPage;
}
extern "C" int clr_munmap(void* at, size_t size) {
    if (!inside(at)) return sys_munmap(at, size);
    Lock l; if ((uintptr_t)at % kPage || !size) return fail(EINVAL); release(index(at), (size + kPage - 1) / kPage); return 0;
}
extern "C" int clr_mprotect(void* at, size_t size, int prot) {
    if (!inside(at)) { int r = sceKernelMprotect(at, size, prot); return r ? fail(r & 0xff) : 0; }
    Lock l; const size_t i = index(at), n = ((uintptr_t)at % kPage + size + kPage - 1) / kPage; int e = protect(i, n, prot); return e ? fail(e) : 0;
}
extern "C" int clr_madvise(void* at, size_t size, int advice) { return inside(at) ? 0 : sys_madvise(at, size, advice); }
extern "C" int clr_posix_madvise(void*, size_t, int) { return 0; }
extern "C" int clr_msync(void* at, size_t size, int flags) { return inside(at) ? 0 : sys_msync(at, size, flags); }
extern "C" int clr_mlock(const void*, size_t) { return 0; }
extern "C" int clr_munlock(const void*, size_t) { return 0; }

bool clr_mem_query(uintptr_t at, uintptr_t* start, intptr_t* size, int* isFree, int* prot) {
    if (!inside((void*)at)) return false; Lock l; size_t i = index((void*)at), a = i, b = i + 1; const Page p = pages[i];
    auto same = [&](size_t k) { return pages[k].used == p.used && !pages[k].mem == !p.mem && pages[k].prot == p.prot; };
    while (a && same(a - 1) && i - a < 65536) a--; while (b < kPages && same(b) && b - i < 65536) b++;
    *start = (uintptr_t)base + a * kPage; *size = (b - a) * kPage; *isFree = !p.used; *prot = p.mem ? p.prot : 0; return true;
}
void* clr_mem_alloc(void* at, size_t size, int prot) {
    Lock l; if (!start()) return nullptr; const size_t n = (size + kPage - 1) / kPage; size_t i;
    if (at && !inside(at)) return nullptr; if (!take(n, at ? index(at) : ~(size_t)0, &i)) return nullptr;
    if (protect(i, n, prot)) { release(i, n); return nullptr; } return base + i * kPage;
}
void clr_mem_stats(size_t* now, size_t* most) { *now = inUse * kPage; *most = peak * kPage; }

extern "C" size_t clr_mem_used(void) { return inUse * kPage; }
