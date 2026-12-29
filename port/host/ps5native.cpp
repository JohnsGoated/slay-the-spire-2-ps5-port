// The function table that the PS5 build of MonoMod (inside Harmony) uses to patch code: memory calls and a JIT hook.
// The host passes its address to managed code in the runtime property PS5_NATIVE_API.
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include "ps5native.h"
#ifdef PS5_APP
#include "clr_mem.h"
#define munmap clr_munmap
#endif

extern "C" void* getJit();
struct VqInfo { uintptr_t start, end; int64_t offset; int prot, type; unsigned flags; char name[32]; char pad[4]; };
extern "C" int sceKernelVirtualQuery(const void* addr, int flags, VqInfo* info, size_t size);

// Pages that only this file asks for; an app process replaces these two with its own (see ps5native.h).
[[maybe_unused]] static void* DefaultMap(void* hint, size_t size, int prot) { void* p = mmap(hint, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    if (p == MAP_FAILED) return nullptr; if ((prot & PROT_EXEC) && ps5native_protect(p, size, prot)) { munmap(p, size); return nullptr; } return p; }
[[maybe_unused]] static int DefaultProtect(void* p, size_t size, int prot) { return mprotect(p, size, prot) ? errno : 0; }
#ifdef PS5_APP
static int AppProtect(void* p, size_t size, int prot) { return clr_mprotect(p, size, prot) ? errno : 0; }
void* (*ps5native_map)(void*, size_t, int) = clr_mem_alloc;
int (*ps5native_protect_raw)(void*, size_t, int) = AppProtect;
#else
void* (*ps5native_map)(void*, size_t, int) = DefaultMap;
int (*ps5native_protect_raw)(void*, size_t, int) = DefaultProtect;
#endif

namespace {
const uintptr_t kPage = 0x4000;

int Query(uintptr_t addr, uintptr_t* start, intptr_t* size, int* isFree) {
    VqInfo q = {}; const uintptr_t top = 0x800000000000;
#ifdef PS5_APP
    int prot; if (clr_mem_query(addr, start, size, isFree, &prot)) return 0;
#endif
    if (sceKernelVirtualQuery((void*)addr, 1 /* this region, or the next one up */, &q, sizeof q) != 0) { q.start = q.end = top; }
    if (q.start <= addr && addr < q.end) { *start = q.start; *size = q.end - q.start; *isFree = 0; return 0; }
    // Free space: where it began isn't reported, so this answers from the asked page up.
    *start = addr & ~(kPage - 1); *size = q.start - *start; *isFree = 1; return 0;
}

void* Alloc(void* at, intptr_t size, int exec) {
    void* p = ps5native_map(at, size, exec ? 7 : 3);
    if (p && at && p != at) { munmap(p, size); return nullptr; }   // the caller needs it exactly there
    return p;
}

int Free(void* p, intptr_t size) { return munmap(p, size) ? errno : 0; }

intptr_t Readable(uintptr_t start, intptr_t guess) {
    uintptr_t at = start, end = start + guess; VqInfo q;
    while (at < end) { q = {};
#ifdef PS5_APP
        uintptr_t s; intptr_t n; int f, prot; if (clr_mem_query(at, &s, &n, &f, &prot)) { if (!(prot & 1)) break; at = s + n; continue; }
#endif
        if (sceKernelVirtualQuery((void*)at, 0, &q, sizeof q) != 0 || !(q.prot & 1)) break; at = q.end; }
    return at <= start ? 0 : (at > end ? end : at) - start;
}

int Patch(void* target, const void* data, void* backup, intptr_t size, int exec) {
    uintptr_t from = (uintptr_t)target & ~(kPage - 1), to = ((uintptr_t)target + size + kPage - 1) & ~(kPage - 1);
    if (int e = ps5native_protect((void*)from, to - from, exec ? 7 : 3)) { printf("ps5native: patch at %p refused, error %d\n", target, e); return e; }
    if (backup) memcpy(backup, target, size);
    memcpy(target, data, size); return 0;
}

// The JIT hook, after MonoMod's helper_macos_arm64.cpp (MIT): run the real compiler, then tell MonoMod about the new code.
typedef int (*CompileFn)(void*, void*, void*, unsigned, uint8_t**, uint32_t*);
typedef int (*PostFn)(void*, void*, void*, unsigned, uint8_t**, uint32_t*, int, void*);
struct AllocArgs { uint32_t hotSize, coldSize, roSize, xcptns, flag; void *hot, *hotRW, *cold, *coldRW, *ro, *roRW; };
typedef void (*AllocFn)(void*, AllocArgs*);
struct HookConfig { CompileFn compile, compileHook; PostFn post; AllocFn alloc, allocHook; } hook;
thread_local int depth; thread_local void* hotRW;

int CompileHook(void* self, void* info, void* method, unsigned flags, uint8_t** entry, uint32_t* size) {
    struct Scope { int err = errno; Scope() { depth++; } ~Scope() { depth--; errno = err; } } scope;
    const bool top = depth == 1; if (top) hotRW = nullptr;
    int r = hook.compile(self, info, method, flags, entry, size);
    return top && r == 0 ? hook.post(self, info, method, flags, entry, size, r, hotRW) : r;
}
void AllocHook(void* self, AllocArgs* a) { hook.alloc(self, a); if (depth == 1) hotRW = a->hotRW; }

void* JitHook(uint32_t runtime, int version) {
    if (runtime != 0x436F7265 /* "Core" */ || version != 60) return nullptr;
    hook.compileHook = CompileHook; hook.allocHook = AllocHook; return &hook;
}

const struct { uintptr_t version, page; void *getJit, *query, *alloc, *free, *readable, *patch, *jitHook; }
    api = {1, kPage, (void*)getJit, (void*)Query, (void*)Alloc, (void*)Free, (void*)Readable, (void*)Patch, (void*)JitHook};
}

// A protection change that adds execute is refused now and then and accepted a moment later (seen by PS5-Dotnet).
int ps5native_protect(void* p, size_t size, int prot) {
    int e = 0;
    for (int i = 0; i < 8; i++) { if (!(e = ps5native_protect_raw(p, size, prot)) || e != EPERM) break; usleep(1000 * (i + 1)); }
    return e;
}
extern "C" const void* ps5native_api() { return &api; }
