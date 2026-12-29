// Loads the game's own Windows libraries (Spine, FMOD and the FMOD add-on) from the player's copy of the game, so that none of them is part of this program.
// Maps the file, gives it the Windows functions it asks for, and translates between Windows' and the console's way of calling functions.
#include "win_lib.h"
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#define WIN __attribute__((ms_abi))
typedef char16_t W; typedef uint32_t D; typedef int32_t B; typedef uint64_t U;
extern "C" void* clr_mmap(void*, size_t, int, int, int, off_t);          // clr_mem.cpp: memory that may hold code

// ---- threads: Windows code reads its per-thread block through %gs. Each such read becomes a call that finds the block by the thread's own address (%fs:0x10).
struct Teb { U f0, stack_base, stack_limit, f18[3], self, f38[4]; void** tls; void* peb; D error; int mods; void* slot[128]; void* fls[128]; void* tls_mem[8]; };
static_assert(__builtin_offsetof(Teb, self) == 0x30 && __builtin_offsetof(Teb, tls) == 0x58 && __builtin_offsetof(Teb, peb) == 0x60, "the places Windows code reads");
extern "C" { struct TebAt { void* thread; Teb* teb; }; __attribute__((visibility("hidden"))) TebAt win_tebs[1024 + 64] __attribute__((aligned(64))); }
struct Mod { char name[80]; uint8_t* base; uint32_t size, exports, tls_size, tls_raw; uint8_t* tls_data; void (WIN **callbacks)(void*, D, void*); B (WIN *entry)(void*, D, void*); };
static Mod mods[8]; static int nmods; static uint8_t peb[0x1000], params[0x1000]; static pthread_key_t teb_key; static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static void* (*volatile fls_free[128])(void*) WIN; static volatile int nslot = 1, nfls = 1;
static inline void* me() { void* p; __asm__("movq %%fs:0x10,%0" : "=r"(p)); return p; }
static inline unsigned home(void* t) { return (uint32_t)(uintptr_t)t * 0x9E3779B1u >> 22; }
static inline TebAt* at(void* t) { for (TebAt* a = win_tebs + home(t);; a++) { void* v = __atomic_load_n(&a->thread, __ATOMIC_ACQUIRE); if (v == t) return a; if (!v || a == win_tebs + 1087) return 0; } }
static void leave(void* v) {
    Teb* t = (Teb*)v; TebAt* a = at(me()); if (!a || a->teb != t) return;
    for (int i = 1; i < nfls && i < 128; i++) if (t->fls[i] && fls_free[i]) { void* x = t->fls[i]; t->fls[i] = 0; fls_free[i](x); }
    for (int i = t->mods; i-- > 0;) { mods[i].entry(mods[i].base, 3, 0); if (mods[i].callbacks) for (auto c = mods[i].callbacks; *c; c++) (*c)(mods[i].base, 3, 0); }
    a->teb = 0; __atomic_store_n(&a->thread, (void*)1, __ATOMIC_RELEASE); for (void* m : t->tls_mem) free(m); free(t->tls); free(t);
}
static void tls_block(Teb* t, int i) { const Mod& m = mods[i]; if (!m.tls_size) return; char* raw = (char*)calloc(1, m.tls_size + 64); t->tls_mem[i] = raw; char* p = (char*)(((uintptr_t)raw + 63) & ~(uintptr_t)63); memcpy(p, m.tls_data, m.tls_raw); t->tls[i] = p; }
static Teb* teb_here(bool run) {
    void* self = me(); TebAt* a = at(self);
    if (!a) {
        Teb* t = (Teb*)calloc(1, sizeof(Teb)); t->self = (U)t; t->tls = (void**)calloc(8, 8); t->peb = peb; pthread_mutex_lock(&mu);
        for (a = win_tebs + home(self); (uintptr_t)a->thread > 1; a++) if (a == win_tebs + 1086) { fprintf(stderr, "win: too many threads\n"); abort(); }
        a->teb = t; __atomic_store_n(&a->thread, self, __ATOMIC_RELEASE); pthread_mutex_unlock(&mu); pthread_setspecific(teb_key, t);
    }
    Teb* t = a->teb; while (run && t->mods < nmods) { const int i = t->mods; tls_block(t, i); t->mods++; if (mods[i].callbacks) for (auto c = mods[i].callbacks; *c; c++) (*c)(mods[i].base, 2, 0); mods[i].entry(mods[i].base, 2, 0); }
    return t;
}
extern "C" __attribute__((visibility("hidden"), used)) void win_enter() { TebAt* a = at(me()); if (__builtin_expect(!a || a->teb->mods < nmods, 0)) teb_here(true); }
static inline Teb* teb() { TebAt* a = at(me()); return a ? a->teb : teb_here(false); }

// win_gs_<register>_<place>: that register = the thread's block's field; every other register and the flags stay as they are
__asm__(R"(
.text
.macro GS r t b off
.p2align 4
win_gs_\r\()_\off:
 pushfq
 pushq %\t
 pushq %\b
 movq %fs:0x10, %\r
 movq %\r, %\t
 imulq $0x9E3779B1-0x100000000, %\t, %\t
 shlq $32, %\t
 shrq $54, %\t
 shlq $4, %\t
 leaq win_tebs(%rip), %\b
 addq %\b, %\t
1: cmpq (%\t), %\r
 je 2f
 addq $16, %\t
 cmpq $0, -16(%\t)
 jne 1b
 ud2
2: movq 8(%\t), %\r
 movq \off(%\r), %\r
 popq %\b
 popq %\t
 popfq
 ret
.endm
.macro GSR r t b
 GS \r, \t, \b, 0x30
 GS \r, \t, \b, 0x58
 GS \r, \t, \b, 0x60
.endm
 GSR rax, rcx, rdx
 GSR rcx, rax, rdx
 GSR rdx, rax, rcx
 GSR rbx, rax, rcx
 GSR rbp, rax, rcx
 GSR rsi, rax, rcx
 GSR rdi, rax, rcx
 GSR r8, rax, rcx
 GSR r9, rax, rcx
 GSR r10, rax, rcx
 GSR r11, rax, rcx
 GSR r12, rax, rcx
 GSR r13, rax, rcx
 GSR r14, rax, rcx
 GSR r15, rax, rcx
.section .data.rel.ro.win_gs,"aw"
.p2align 3
.globl win_gs_table
.hidden win_gs_table
win_gs_table:
.macro GST r
 .quad win_gs_\r\()_0x30, win_gs_\r\()_0x58, win_gs_\r\()_0x60
.endm
 GST rax
 GST rcx
 GST rdx
 GST rbx
 .quad 0, 0, 0
 GST rbp
 GST rsi
 GST rdi
 GST r8
 GST r9
 GST r10
 GST r11
 GST r12
 GST r13
 GST r14
 GST r15
.text
# %r11: a function of this program, called the Windows way with up to 12 whole-number arguments
.p2align 4
.globl win_out
.hidden win_out
win_out:
 pushq %rbp
 movq %rsp, %rbp
 pushq %rdi
 pushq %rsi
 subq $208, %rsp
 movaps %xmm6, 48(%rsp)
 movaps %xmm7, 64(%rsp)
 movaps %xmm8, 80(%rsp)
 movaps %xmm9, 96(%rsp)
 movaps %xmm10, 112(%rsp)
 movaps %xmm11, 128(%rsp)
 movaps %xmm12, 144(%rsp)
 movaps %xmm13, 160(%rsp)
 movaps %xmm14, 176(%rsp)
 movaps %xmm15, 192(%rsp)
 movups 0x40(%rbp), %xmm0
 movups 0x50(%rbp), %xmm1
 movups 0x60(%rbp), %xmm2
 movups %xmm0, (%rsp)
 movups %xmm1, 16(%rsp)
 movups %xmm2, 32(%rsp)
 movq %rcx, %rdi
 movq %rdx, %rsi
 movq %r8, %rdx
 movq %r9, %rcx
 movq 0x30(%rbp), %r8
 movq 0x38(%rbp), %r9
 xorl %eax, %eax
 call *%r11
 movaps 48(%rsp), %xmm6
 movaps 64(%rsp), %xmm7
 movaps 80(%rsp), %xmm8
 movaps 96(%rsp), %xmm9
 movaps 112(%rsp), %xmm10
 movaps 128(%rsp), %xmm11
 movaps 144(%rsp), %xmm12
 movaps 160(%rsp), %xmm13
 movaps 176(%rsp), %xmm14
 movaps 192(%rsp), %xmm15
 addq $208, %rsp
 popq %rsi
 popq %rdi
 popq %rbp
 ret
# %r11: a Windows function, called this program's way with up to 10 whole-number arguments
.p2align 4
.globl win_in
.hidden win_in
win_in:
 pushq %rbp
 movq %rsp, %rbp
 subq $144, %rsp
 movq %rdi, 80(%rsp)
 movq %rsi, 88(%rsp)
 movq %rdx, 96(%rsp)
 movq %rcx, 104(%rsp)
 movq %r8, 32(%rsp)
 movq %r9, 40(%rsp)
 movq %r11, 112(%rsp)
 movups 0x10(%rbp), %xmm0
 movups 0x20(%rbp), %xmm1
 movups %xmm0, 48(%rsp)
 movups %xmm1, 64(%rsp)
 call win_enter
 movq 80(%rsp), %rcx
 movq 88(%rsp), %rdx
 movq 96(%rsp), %r8
 movq 104(%rsp), %r9
 call *112(%rsp)
 leave
 ret
# the same, for one that gives back a Windows function
.p2align 4
.globl win_in_fn
.hidden win_in_fn
win_in_fn:
 pushq %rbp
 movq %rsp, %rbp
 call win_in
 movq %rax, %rdi
 call win_callable
 popq %rbp
 ret
)");
extern "C" { extern void* const win_gs_table[48] __attribute__((visibility("hidden"))); void win_out(); void win_in(); void win_in_fn(); __attribute__((visibility("hidden"), used)) void* win_callable(void*); }

// ---- small pieces of code that carry one function's address: mov $f,%r11; mov $common,%rax; jmp *%rax
static uint8_t *code, *code_end; struct Made { void *f, *common, *made; }; static Made made[8192];
static uint8_t* room(size_t n) { if (code + n > code_end) { code = (uint8_t*)clr_mmap(0, 0x40000, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANON, -1, 0); if (code == MAP_FAILED) { fprintf(stderr, "win: no memory for code\n"); abort(); } code_end = code + 0x40000; } uint8_t* p = code; code += (n + 15) & ~(size_t)15; return p; }
static void* piece(void* f, void* common, int narrow = -1) {   // narrow: the one-byte argument, whose other bits Windows code leaves as they were
    if (!f) return 0; const unsigned h = ((uintptr_t)f >> 4 ^ (uintptr_t)f >> 16 ^ (uintptr_t)common >> 5) & 8191;
    for (unsigned i = h;; i = (i + 1) & 8191) { Made& m = made[i]; void* k = __atomic_load_n(&m.made, __ATOMIC_ACQUIRE); if (!k) break; if (m.f == f && m.common == common) return k; }
    pthread_mutex_lock(&mu); unsigned i = h, n = 0; for (; made[i].made; i = (i + 1) & 8191) { if (made[i].f == f && made[i].common == common) { pthread_mutex_unlock(&mu); return made[i].made; } if (++n > 8000) { fprintf(stderr, "win: too many functions\n"); abort(); } }
    uint8_t *p = room(48), *q = p;
    static const uint8_t z[4][4] = {{0x0f, 0xb6, 0xc9, 0x90}, {0x0f, 0xb6, 0xd2, 0x90}, {0x45, 0x0f, 0xb6, 0xc0}, {0x45, 0x0f, 0xb6, 0xc9}};
    if (narrow >= 0 && narrow < 4) { memcpy(q, z[narrow], 4); q += 4; } else if (narrow >= 4) { const uint8_t a[] = {0x81, 0x64, 0x24, (uint8_t)(0x28 + 8 * (narrow - 4)), 0xff, 0, 0, 0}; memcpy(q, a, 8); q += 8; }
    *q++ = 0x49; *q++ = 0xbb; memcpy(q, &f, 8); q += 8; *q++ = 0x48; *q++ = 0xb8; memcpy(q, &common, 8); q += 8; *q++ = 0xff; *q++ = 0xe0;
    made[i].f = f; made[i].common = common; __atomic_store_n(&made[i].made, (void*)p, __ATOMIC_RELEASE); pthread_mutex_unlock(&mu); return p;
}
extern "C" void* win_callable(void* f) { return piece(f, (void*)win_in); }
void* win_for_windows(void* f, int narrow) { return piece(f, (void*)win_out, narrow); }
void* win_callable_giving_function(void* f) { return piece(f, (void*)win_in_fn); }

// ---- text
static size_t len16(const W* s) { size_t n = 0; while (s[n]) n++; return n; }
static size_t to8(const W* s, size_t n, char* o, size_t max, bool utf) {
    size_t k = 0; auto put = [&](unsigned c) { if (o && k < max) o[k] = (char)c; k++; };
    for (size_t i = 0; i < n; i++) { uint32_t c = s[i]; if (!utf) { put(c < 256 ? c : '?'); continue; } if (c >= 0xD800 && c < 0xDC00 && i + 1 < n) c = 0x10000 + ((c - 0xD800) << 10) + (s[++i] - 0xDC00);
        if (c < 0x80) put(c); else if (c < 0x800) { put(0xC0 | c >> 6); put(0x80 | (c & 63)); } else if (c < 0x10000) { put(0xE0 | c >> 12); put(0x80 | (c >> 6 & 63)); put(0x80 | (c & 63)); } else { put(0xF0 | c >> 18); put(0x80 | (c >> 12 & 63)); put(0x80 | (c >> 6 & 63)); put(0x80 | (c & 63)); } }
    return k;
}
static size_t to16(const char* in, size_t n, W* o, size_t max, bool utf) {
    const uint8_t* s = (const uint8_t*)in; size_t k = 0; auto put = [&](unsigned c) { if (o && k < max) o[k] = (W)c; k++; };
    for (size_t i = 0; i < n;) { uint32_t c = s[i++]; if (utf && c >= 0xC0) { int m = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1; c &= 0x3F >> m; while (m-- && i < n && (s[i] & 0xC0) == 0x80) c = c << 6 | (s[i++] & 63); } if (c >= 0x10000) { c -= 0x10000; put(0xD800 | c >> 10); put(0xDC00 | (c & 1023)); } else put(c); }
    return k;
}
static const char* show(const W* s) { static __thread char b[300]; if (!s) return "(none)"; const size_t n = to8(s, len16(s), b, 299, true); b[n < 299 ? n : 299] = 0; return b; }

static bool same(const char* a, const char* b, size_t n = ~(size_t)0) { for (; n--; a++, b++) { const char x = *a >= 'A' && *a <= 'Z' ? *a + 32 : *a, y = *b >= 'A' && *b <= 'Z' ? *b + 32 : *b; if (x != y) return false; if (!x) break; } return true; }
static bool has(const char* s, const char* what) { const size_t n = strlen(what); for (; *s; s++) if (same(s, what, n)) return true; return false; }

// ---- the Windows functions. SRW locks and condition variables are one word that starts at 0; waiting happens on one of 64 shared pairs.
struct Park { pthread_mutex_t m; pthread_cond_t c; }; static Park parks[64]; static Park& park(void* p) { return parks[((uintptr_t)p >> 3 ^ (uintptr_t)p >> 9) & 63]; }
static void until(timespec* t, D ms) { clock_gettime(CLOCK_REALTIME, t); t->tv_sec += ms / 1000; t->tv_nsec += (long)(ms % 1000) * 1000000; if (t->tv_nsec >= 1000000000) { t->tv_sec++; t->tv_nsec -= 1000000000; } }
static WIN uint8_t TryAcquireSRWLockExclusive(U* l) { U z = 0; return __atomic_compare_exchange_n(l, &z, 1, false, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED); }
static WIN void AcquireSRWLockExclusive(U* l) {
    for (int i = 0; i < 100; i++) { U z = 0; if (__atomic_compare_exchange_n(l, &z, 1, false, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) return; __builtin_ia32_pause(); }
    Park& p = park(l); pthread_mutex_lock(&p.m); while (__atomic_exchange_n(l, 2, __ATOMIC_ACQUIRE)) pthread_cond_wait(&p.c, &p.m); pthread_mutex_unlock(&p.m);
}
static WIN void ReleaseSRWLockExclusive(U* l) { if (__atomic_exchange_n(l, 0, __ATOMIC_RELEASE) == 2) { Park& p = park(l); pthread_mutex_lock(&p.m); pthread_cond_broadcast(&p.c); pthread_mutex_unlock(&p.m); } }
static WIN void WakeAllConditionVariable(U* v) { Park& p = park(v); pthread_mutex_lock(&p.m); ++*v; pthread_cond_broadcast(&p.c); pthread_mutex_unlock(&p.m); }
static WIN B SleepConditionVariableSRW(U* v, U* l, D ms, D) {
    const U was = __atomic_load_n(v, __ATOMIC_ACQUIRE); bool late = false; timespec t; if (ms != ~0u) until(&t, ms); ReleaseSRWLockExclusive(l); Park& p = park(v); pthread_mutex_lock(&p.m);
    while (*v == was && !late) { if (ms == ~0u) pthread_cond_wait(&p.c, &p.m); else late = pthread_cond_timedwait(&p.c, &p.m, &t) == ETIMEDOUT; }
    pthread_mutex_unlock(&p.m); AcquireSRWLockExclusive(l); if (late) teb()->error = 1460; return !late;
}
struct Crit { pthread_mutex_t* m; U rest[4]; };
static WIN void InitializeCriticalSection(Crit* c) { memset(c, 0, 40); c->m = (pthread_mutex_t*)malloc(sizeof *c->m); pthread_mutexattr_t a; pthread_mutexattr_init(&a); pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE); pthread_mutex_init(c->m, &a); pthread_mutexattr_destroy(&a); }
static WIN B InitializeCriticalSectionAndSpinCount(Crit* c, D) { InitializeCriticalSection(c); return 1; } static WIN B InitializeCriticalSectionEx(Crit* c, D, D) { InitializeCriticalSection(c); return 1; }
static WIN void EnterCriticalSection(Crit* c) { pthread_mutex_lock(c->m); } static WIN void LeaveCriticalSection(Crit* c) { pthread_mutex_unlock(c->m); } static WIN B TryEnterCriticalSection(Crit* c) { return !pthread_mutex_trylock(c->m); }
static WIN void DeleteCriticalSection(Crit* c) { if (c->m) { pthread_mutex_destroy(c->m); free(c->m); c->m = 0; } }
// events (0, 1 by hand), semaphores (2) and threads (3)
struct Obj { int kind, n, refs; D code; pthread_mutex_t m; pthread_cond_t c; D (WIN *run)(void*); void* arg; };
static Obj* obj(int kind, int n) { Obj* o = (Obj*)calloc(1, sizeof(Obj)); o->kind = kind; o->n = n; o->refs = 1; pthread_mutex_init(&o->m, 0); pthread_cond_init(&o->c, 0); return o; }
static bool is_obj(void* h) { return (uintptr_t)h > 0x10000 && (intptr_t)h > 0; }
static void drop(Obj* o) { pthread_mutex_lock(&o->m); const int r = --o->refs; pthread_mutex_unlock(&o->m); if (!r) { pthread_mutex_destroy(&o->m); pthread_cond_destroy(&o->c); free(o); } }
static WIN void* CreateEventA(void*, B hand, B on, void*) { return obj(hand ? 1 : 0, on ? 1 : 0); } static WIN void* CreateSemaphoreA(void*, int n, int, void*) { return obj(2, n); }
static WIN B SetEvent(Obj* o) { pthread_mutex_lock(&o->m); o->n = 1; pthread_cond_broadcast(&o->c); pthread_mutex_unlock(&o->m); return 1; } static WIN B ResetEvent(Obj* o) { pthread_mutex_lock(&o->m); o->n = 0; pthread_mutex_unlock(&o->m); return 1; }
static WIN B ReleaseSemaphore(Obj* o, int n, int* was) { pthread_mutex_lock(&o->m); if (was) *was = o->n; o->n += n; pthread_cond_broadcast(&o->c); pthread_mutex_unlock(&o->m); return 1; }
static WIN D WaitForSingleObject(Obj* o, D ms) {
    if (!is_obj(o)) return 0; timespec t; if (ms != ~0u) until(&t, ms); int late = 0; pthread_mutex_lock(&o->m);
    while (!o->n && !late) { if (ms == ~0u) pthread_cond_wait(&o->c, &o->m); else if (!ms) late = 1; else late = pthread_cond_timedwait(&o->c, &o->m, &t) == ETIMEDOUT; }
    const bool got = o->n; if (got) { if (o->kind == 0) o->n = 0; else if (o->kind == 2) o->n--; } pthread_mutex_unlock(&o->m); return got ? 0 : 258;
}
static WIN D WaitForSingleObjectEx(Obj* o, D ms, B) { return WaitForSingleObject(o, ms); }
static WIN B CloseHandle(void* h) { if (is_obj(h)) drop((Obj*)h); return 1; }
static pthread_key_t thread_key; static void ended(void* v) { Obj* o = (Obj*)v; pthread_mutex_lock(&o->m); o->n = 1; pthread_cond_broadcast(&o->c); pthread_mutex_unlock(&o->m); drop(o); }
static void* thread_main(void* v) { Obj* o = (Obj*)v; pthread_setspecific(thread_key, o); win_enter(); o->code = o->run(o->arg); return 0; }
static WIN void* CreateThread(void*, size_t stack, D (WIN *f)(void*), void* arg, D, D* id) {
    Obj* o = obj(3, 0); o->run = f; o->arg = arg; o->refs = 2; o->code = 259; pthread_t t; pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a, stack < 1 << 18 ? 1 << 18 : stack); pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    const int r = pthread_create(&t, &a, thread_main, o); pthread_attr_destroy(&a); if (r) { fprintf(stderr, "win: no thread: %d\n", r); free(o); return 0; } if (id) *id = (D)((uintptr_t)t >> 4); return o;
}
static WIN void ExitThread(D code) { if (Obj* o = (Obj*)pthread_getspecific(thread_key)) o->code = code; pthread_exit(0); } static WIN void FreeLibraryAndExitThread(void*, D code) { ExitThread(code); }
static WIN B GetExitCodeThread(Obj* o, D* c) { *c = o->code; return 1; } static WIN D GetCurrentThreadId() { return (D)((uintptr_t)me() >> 4) | 1; } static WIN void* GetCurrentThread() { return (void*)-2; } static WIN void* GetCurrentProcess() { return (void*)-1; } static WIN D GetCurrentProcessId() { return 1; }
static WIN U SetThreadAffinityMask(void*, U) { return 0xff; } static WIN B SetThreadPriority(void*, int) { return 1; } static WIN void Sleep(D ms) { if (ms) usleep(ms * 1000); else sched_yield(); }
static WIN D TlsAlloc() { const int i = __atomic_fetch_add(&nslot, 1, __ATOMIC_RELAXED); return i < 128 ? i : ~0u; } static WIN void* TlsGetValue(D i) { Teb* t = teb(); t->error = 0; return i < 128 ? t->slot[i] : 0; } static WIN B TlsSetValue(D i, void* v) { if (i >= 128) return 0; teb()->slot[i] = v; return 1; } static WIN B TlsFree(D) { return 1; }
static WIN D FlsAlloc(void* (WIN *f)(void*)) { const int i = __atomic_fetch_add(&nfls, 1, __ATOMIC_RELAXED); if (i >= 128) return ~0u; fls_free[i] = f; return i; } static WIN void* FlsGetValue(D i) { Teb* t = teb(); t->error = 0; return i < 128 ? t->fls[i] : 0; } static WIN B FlsSetValue(D i, void* v) { if (i >= 128) return 0; teb()->fls[i] = v; return 1; } static WIN B FlsFree(D i) { if (i < 128) fls_free[i] = 0; return 1; }
static WIN D GetLastError() { return teb()->error; } static WIN void SetLastError(D e) { teb()->error = e; }
static U ns() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (U)t.tv_sec * 1000000000u + t.tv_nsec; }
static WIN B QueryPerformanceCounter(U* v) { *v = ns() / 100; return 1; } static WIN B QueryPerformanceFrequency(U* v) { *v = 10000000; return 1; } static WIN D timeGetTime() { return (D)(ns() / 1000000); }
static WIN void GetSystemTimeAsFileTime(U* v) { timespec t; clock_gettime(CLOCK_REALTIME, &t); *v = ((U)t.tv_sec + 11644473600ull) * 10000000 + t.tv_nsec / 100; } static WIN D GetTimeZoneInformation(void* p) { memset(p, 0, 172); return 0; }
// memory, with its size in front
static WIN void* GetProcessHeap() { return (void*)0x10; } static WIN void* HeapAlloc(void*, D flags, size_t n) { U* p = (U*)malloc(n + 16); if (!p) return 0; p[0] = n; if (flags & 8) memset(p + 2, 0, n); return p + 2; } static WIN B HeapFree(void*, D, U* p) { if (p) free(p - 2); return 1; } static WIN size_t HeapSize(void*, D, U* p) { return p ? p[-2] : ~(size_t)0; }
static WIN void* HeapReAlloc(void* h, D flags, U* p, size_t n) { if (!p) return HeapAlloc(h, flags, n); if (flags & 16) return n <= p[-2] ? p : 0; const size_t was = p[-2]; U* q = (U*)realloc(p - 2, n + 16); if (!q) return 0; q[0] = n; if (flags & 8 && n > was) memset((char*)(q + 2) + was, 0, n - was); return q + 2; }
static WIN B VirtualProtect(void*, size_t, D, D* was) { if (was) *was = 4; return 1; } static WIN void* EncodePointer(void* p) { return p; }
static WIN void InitializeSListHead(U* h) { h[0] = h[1] = 0; } static WIN void* InterlockedFlushSList(U* h) { h[0] = 0; return (void*)__atomic_exchange_n(&h[1], 0, __ATOMIC_ACQ_REL); }
// the program and its libraries
static WIN void* GetProcAddress(void*, const char*); static WIN void* GetModuleHandleW(const W* n) { if (!n) return mods[0].base; const char* s = show(n); if (has(s, "kernel32") || has(s, "ntdll")) return (void*)0x1000; teb()->error = 126; return 0; } static WIN B GetModuleHandleExW(D, const W* n, void** h) { *h = nmods ? mods[0].base : 0; return !n || *h; }
static WIN void* LoadLibraryExW(const W* n, void*, D) { (void)n; teb()->error = 126; return 0; } static WIN void* LoadLibraryW(const W*) { teb()->error = 126; return 0; } static WIN void* LoadLibraryA(const char*) { teb()->error = 126; return 0; } static WIN B FreeLibrary(void*) { return 1; }
static WIN D GetModuleFileNameW(void*, W* o, D n) { static const W p[] = u"C:\\game\\game.exe"; const D k = sizeof p / 2 - 1; if (n <= k) return 0; memcpy(o, p, sizeof p); return k; }
static WIN void GetStartupInfoW(void* p) { memset(p, 0, 104); *(D*)p = 104; } static WIN const char* GetCommandLineA() { return "game"; } static WIN const W* GetCommandLineW() { return u"game"; } static WIN W* GetEnvironmentStringsW() { return (W*)calloc(4, 2); } static WIN B FreeEnvironmentStringsW(void* p) { free(p); return 1; } static WIN B SetEnvironmentVariableW(void*, void*) { return 1; }
static WIN B IsProcessorFeaturePresent(D f) { return f == 10 || f == 13 || f == 6 || f == 2; } static WIN B IsDebuggerPresent() { return 0; }
static void dead(const char* why, U a) { fprintf(stderr, "win: %s 0x%llx\n", why, (unsigned long long)a); fflush(stderr); abort(); }
static WIN void ExitProcess(D c) { dead("the library ended the program:", c); } static WIN B TerminateProcess(void*, D c) { dead("the library stopped the program:", c); return 0; } static WIN void RaiseException(D c, D, D, U*) { dead("exception", c); } static WIN void RtlUnwindEx(void*, void*, void* r, void*, void*, void*) { dead("unwinding", (U)r); }
static WIN int UnhandledExceptionFilter(void*) { return 1; } static WIN void* SetUnhandledExceptionFilter(void*) { return 0; } static WIN void RtlCaptureContext(void* p) { memset(p, 0, 1232); } static WIN void* RtlLookupFunctionEntry(U, U* b, void*) { if (b) *b = 0; return 0; } static WIN void* RtlVirtualUnwind(D, U, U, void*, void*, void*, U*, void*) { return 0; }
static WIN void* RtlPcToFileHeader(uint8_t* pc, void** b) { *b = 0; for (int i = 0; i < nmods; i++) if (pc >= mods[i].base && pc < mods[i].base + mods[i].size) *b = mods[i].base; return *b; }
// files: only what the libraries print; the game's files reach them through the engine
static WIN void* GetStdHandle(D n) { return (void*)(uintptr_t)(0x20 + (~n & 15)); } static WIN B SetStdHandle(D, void*) { return 1; } static WIN D GetFileType(void* h) { return is_obj(h) ? 0 : 2; } static WIN B GetConsoleMode(void*, D* m) { *m = 0; return 0; } static WIN D GetConsoleOutputCP() { return 65001; } static WIN B FlushFileBuffers(void*) { return 1; }
static WIN B WriteFile(void* h, const void* p, D n, D* done, void*) { if (!is_obj(h)) fwrite(p, 1, n, stderr); if (done) *done = n; return 1; } static WIN B WriteConsoleW(void*, const W* p, D n, D* done, void*) { char b[512]; fwrite(b, 1, to8(p, n < 120 ? n : 120, b, 512, true), stderr); if (done) *done = n; return 1; }
static WIN void* CreateFileW(const W* n, D, D, void*, D, D, void*) { fprintf(stderr, "win: file refused: %s\n", show(n)); teb()->error = 2; return (void*)-1; } static WIN B no_file() { teb()->error = 6; return 0; } static WIN void* FindFirstFileExW(void*, int, void*, int, void*, D) { teb()->error = 2; return (void*)-1; }
static WIN void OutputDebugStringA(const char* s) { fprintf(stderr, "win: %s", s); } static WIN void OutputDebugStringW(const W* s) { fprintf(stderr, "win: %s", show(s)); }
// languages: Western European letters
static WIN D GetACP() { return 1252; } static WIN B IsValidCodePage(D) { return 1; } struct Cp { D max; uint8_t def[2], lead[12]; }; static WIN B GetCPInfo(D cp, Cp* p) { memset(p, 0, sizeof *p); p->max = cp == 65001 ? 4 : 1; p->def[0] = '?'; return 1; }
static WIN int MultiByteToWideChar(D cp, D, const char* s, int n, W* o, int max) { const size_t l = n < 0 ? strlen(s) + 1 : n, k = to16(s, l, max ? o : 0, max, cp == 65001); if (max && k > (size_t)max) { teb()->error = 122; return 0; } return (int)k; }
static WIN int WideCharToMultiByte(D cp, D, const W* s, int n, char* o, int max, const char*, B* used) { if (used) *used = 0; const size_t l = n < 0 ? len16(s) + 1 : n, k = to8(s, l, max ? o : 0, max, cp == 65001); if (max && k > (size_t)max) { teb()->error = 122; return 0; } return (int)k; }
static W up(W c) { return (c >= 'a' && c <= 'z') || (c >= 0xE0 && c <= 0xFE && c != 0xF7) ? c - 32 : c; } static W low(W c) { return (c >= 'A' && c <= 'Z') || (c >= 0xC0 && c <= 0xDE && c != 0xD7) ? c + 32 : c; }
static WIN int LCMapStringW(D, D flags, const W* s, int n, W* o, int max) { const int l = n < 0 ? (int)len16(s) + 1 : n; if (!max) return l; if (max < l) { teb()->error = 122; return 0; } for (int i = 0; i < l; i++) o[i] = flags & 0x200 ? up(s[i]) : flags & 0x100 ? low(s[i]) : s[i]; return l; }
static WIN B GetStringTypeW(D type, const W* s, int n, uint16_t* o) { const int l = n < 0 ? (int)len16(s) + 1 : n; for (int i = 0; i < l; i++) { const W c = s[i]; uint16_t t = 0; if (type == 1) { if (c != low(c)) t |= 1 | 0x100; if (c != up(c)) t |= 2 | 0x100; if (c >= '0' && c <= '9') t |= 4 | 0x80; if ((c | 32) >= 'a' && (c | 32) <= 'f') t |= 0x80; if (c == ' ' || (c >= 9 && c <= 13)) t |= 8; if (c == ' ' || c == 9) t |= 0x40; if (c < 32 || c == 127) t |= 0x20; if (c > 32 && c < 127 && !(t & 0x104)) t |= 0x10; t |= 0x200; } o[i] = t; } return 1; }
static WIN int CompareStringW(D, D flags, const W* a, int n, const W* b, int m) { if (n < 0) n = len16(a); if (m < 0) m = len16(b); for (int i = 0; i < n && i < m; i++) { const W x = flags & 1 ? low(a[i]) : a[i], y = flags & 1 ? low(b[i]) : b[i]; if (x != y) return x < y ? 1 : 3; } return n == m ? 2 : n < m ? 1 : 3; }
static WIN D GetFullPathNameW(const W* s, D n, W* o, W** part) { const D l = len16(s); if (part) *part = 0; if (n <= l) return l + 1; memcpy(o, s, l * 2 + 2); return l; } static WIN D GetCurrentDirectoryW(D n, W* o) { if (n < 4) return 4; memcpy(o, u"C:\\", 8); return 3; }
static WIN U zero() { return 0; } static WIN U one() { return 1; } static WIN int minus() { return -1; } static WIN int com_no() { return (int)0x80004002; } static WIN int reg_no() { return 2; } static WIN int net_no() { return 10091; }
// Windows' list of sound devices, which FMOD wants to see before it starts: an empty one, since the sound goes out another way
static WIN int com_same(void* o, void*, void** r) { *r = o; return 0; } static WIN int no_device() { return (int)0x80070490; } static WIN int none(void*, D* n) { *n = 0; return 0; } static WIN int empty_list(void*, int, D, void** r);
static void* const list_f[] = {(void*)com_same, (void*)one, (void*)one, (void*)none, (void*)no_device}; static const void* const* list_o = list_f; static WIN int empty_list(void*, int, D, void** r) { *r = &list_o; return 0; }
static void* const devices_f[] = {(void*)com_same, (void*)one, (void*)one, (void*)empty_list, (void*)no_device, (void*)no_device, (void*)zero, (void*)zero}; static const void* const* devices_o = devices_f;
static WIN int CoCreateInstance(const D* id, void*, D, const D*, void** r) { if (*id == 0xbcde0395) { *r = &devices_o; return 0; } *r = 0; return (int)0x80040154; }
static WIN int CoCreateGuid(U* g) { g[0] = ns() * 0x9E3779B97F4A7C15ull; g[1] = g[0] ^ (U)g; return 0; } static WIN void* CoTaskMemAlloc(size_t n) { return malloc(n); } static WIN void CoTaskMemFree(void* p) { free(p); } static WIN uint16_t swap16(uint16_t v) { return (uint16_t)(v << 8 | v >> 8); } static WIN D swap32(D v) { return __builtin_bswap32(v); }

struct Name { const char* n; void* f; };
#define S(x) {#x, (void*)x},
#define L(x, f) {#x, (void*)f},
static const Name names[] = {
    S(TryAcquireSRWLockExclusive) S(AcquireSRWLockExclusive) S(ReleaseSRWLockExclusive) S(WakeAllConditionVariable) L(WakeConditionVariable, WakeAllConditionVariable) S(SleepConditionVariableSRW) S(InitializeCriticalSection) S(InitializeCriticalSectionAndSpinCount) S(InitializeCriticalSectionEx) S(EnterCriticalSection) S(LeaveCriticalSection) S(TryEnterCriticalSection) S(DeleteCriticalSection)
    S(CreateEventA) L(CreateEventW, CreateEventA) S(CreateSemaphoreA) S(SetEvent) S(ResetEvent) S(ReleaseSemaphore) S(WaitForSingleObject) S(WaitForSingleObjectEx) S(CloseHandle) S(CreateThread) S(ExitThread) S(FreeLibraryAndExitThread) S(GetExitCodeThread) S(GetCurrentThreadId) S(GetCurrentThread) S(GetCurrentProcess) S(GetCurrentProcessId) S(SetThreadAffinityMask) S(SetThreadPriority) S(Sleep)
    S(TlsAlloc) S(TlsGetValue) S(TlsSetValue) S(TlsFree) S(FlsAlloc) S(FlsGetValue) S(FlsSetValue) S(FlsFree) S(GetLastError) S(SetLastError) S(QueryPerformanceCounter) S(QueryPerformanceFrequency) S(timeGetTime) S(GetSystemTimeAsFileTime) S(GetTimeZoneInformation) S(GetProcessHeap) S(HeapAlloc) S(HeapFree) S(HeapSize) S(HeapReAlloc) S(VirtualProtect) S(EncodePointer) S(InitializeSListHead) S(InterlockedFlushSList)
    S(GetProcAddress) S(GetModuleHandleW) S(GetModuleHandleExW) S(LoadLibraryExW) S(LoadLibraryW) S(LoadLibraryA) S(FreeLibrary) S(GetModuleFileNameW) S(GetStartupInfoW) S(GetCommandLineA) S(GetCommandLineW) S(GetEnvironmentStringsW) S(FreeEnvironmentStringsW) S(SetEnvironmentVariableW) S(IsProcessorFeaturePresent) S(IsDebuggerPresent) S(ExitProcess) S(TerminateProcess) S(RaiseException) S(RtlUnwindEx) S(UnhandledExceptionFilter) S(SetUnhandledExceptionFilter) S(RtlCaptureContext) S(RtlLookupFunctionEntry) S(RtlVirtualUnwind) S(RtlPcToFileHeader)
    S(GetStdHandle) S(SetStdHandle) S(GetFileType) S(GetConsoleMode) S(GetConsoleOutputCP) S(FlushFileBuffers) S(WriteFile) S(WriteConsoleW) S(CreateFileW) S(FindFirstFileExW) L(FindNextFileW, no_file) L(FindClose, one) L(ReadFile, no_file) L(ReadConsoleW, no_file) L(SetFilePointer, minus) L(SetFilePointerEx, no_file) L(GetFileSizeEx, no_file) L(SetEndOfFile, no_file) L(GetDriveTypeW, one) L(GetFileInformationByHandle, no_file) L(PeekNamedPipe, no_file) L(SystemTimeToTzSpecificLocalTime, zero) L(FileTimeToSystemTime, zero) S(OutputDebugStringA) S(OutputDebugStringW)
    S(GetACP) L(GetOEMCP, GetACP) S(IsValidCodePage) S(GetCPInfo) S(MultiByteToWideChar) S(WideCharToMultiByte) S(LCMapStringW) S(GetStringTypeW) S(CompareStringW) S(GetFullPathNameW) S(GetCurrentDirectoryW)
    L(CoInitializeEx, zero) L(CoUninitialize, zero) S(CoCreateInstance) S(CoCreateGuid) L(PropVariantClear, zero) S(CoTaskMemAlloc) S(CoTaskMemFree) L(CLSIDFromString, com_no) L(RegOpenKeyExA, reg_no) L(RegQueryInfoKeyA, reg_no) L(RegEnumKeyExA, reg_no) L(RegQueryValueExA, reg_no) L(RegCloseKey, zero) L(freeaddrinfo, zero) L(getaddrinfo, net_no) L(WSAIoctl, minus) L(#115, net_no) L(#116, zero) L(#111, net_no) L(#8, swap32) L(#9, swap16)
};
static void* known(const char* n) { for (const Name& x : names) if (!strcmp(x.n, n)) return x.f; return 0; }
static WIN void* GetProcAddress(void* h, const char* n) { if ((uintptr_t)n < 0x10000) return 0; if (h == (void*)0x1000) { void* f = known(n); if (!f) teb()->error = 127; return f; } return 0; }
static WIN U missing(const char* n) { fprintf(stderr, "win: %s was called and isn't there\n", n); return 0; }

// ---- the loader
template <class T> static T& rd(void* p) { return *(T*)p; }
void* win_function(const char* lib, const char* n) {
    for (int i = 0; i < nmods; i++) { const Mod& m = mods[i]; if (!m.exports || (lib && !same(m.name, lib))) continue; D* e = (D*)(m.base + m.exports); const D count = e[6]; D *fn = (D*)(m.base + e[7]), *nm = (D*)(m.base + e[8]); uint16_t* or_ = (uint16_t*)(m.base + e[9]);
        int lo = 0, hi = (int)count - 1; while (lo <= hi) { const int k = (lo + hi) / 2, c = strcmp((char*)m.base + nm[k], n); if (!c) return m.base + fn[or_[k]]; if (c < 0) lo = k + 1; else hi = k - 1; } }
    return 0;
}
static int patch_gs(uint8_t* p, size_t n, uint8_t* jumps) {
    int c = 0; for (int i = 0; i < 48; i++) { const uint8_t j[] = {0xff, 0x25, 0, 0, 0, 0}; memcpy(jumps + i * 16, j, 6); memcpy(jumps + i * 16 + 6, &win_gs_table[i], 8); }
    for (size_t i = 0; i + 9 <= n; i++) {
        if (p[i] != 0x65 || (p[i + 1] & 0xfb) != 0x48 || p[i + 2] != 0x8b || (p[i + 3] & 0xc7) != 4 || p[i + 4] != 0x25 || p[i + 6] || p[i + 7] || p[i + 8]) continue;
        const int r = (p[i + 3] >> 3 & 7) | (p[i + 1] & 4) << 1, off = p[i + 5], k = off == 0x30 ? 0 : off == 0x58 ? 1 : off == 0x60 ? 2 : off == 0x10 ? 3 : -1; if (k < 0 || r == 4) { fprintf(stderr, "win: thread field 0x%x not known\n", off); return -1; }
        if (k == 3) { const uint8_t m[] = {(uint8_t)(0x48 | r >> 3), 0xc7, (uint8_t)(0xc0 | (r & 7)), 0, 0, 0, 0, 0x66, 0x90}; memcpy(p + i, m, 9); }   // the stack's end, for stepping through big frames: 0, no steps
        else { const int32_t d = (int32_t)(jumps + (r * 3 + k) * 16 - (p + i + 5)); p[i] = 0xe8; memcpy(p + i + 1, &d, 4); const uint8_t m[] = {0x0f, 0x1f, 0x40, 0}; memcpy(p + i + 5, m, 4); }
        c++; i += 8;
    }
    return c;
}
bool win_load(const char* path, const WinReplace* replace) {
    static bool ready; if (!ready) { ready = true; if (me() != (void*)pthread_self()) { fprintf(stderr, "win: the thread's address isn't where it was expected\n"); return false; } pthread_key_create(&teb_key, leave); pthread_key_create(&thread_key, ended); for (Park& p : parks) { pthread_mutex_init(&p.m, 0); pthread_cond_init(&p.c, 0); } *(void**)(peb + 0x20) = params; *(void**)(peb + 0x30) = (void*)0x10; }
    const char* name = strrchr(path, '/') ? strrchr(path, '/') + 1 : path; if (nmods == 8) return false; FILE* f = fopen(path, "rb"); if (!f) { fprintf(stderr, "win: %s is missing\n", path); return false; }
    fseek(f, 0, SEEK_END); const size_t size = ftell(f); rewind(f); uint8_t* in = (uint8_t*)malloc(size); const bool ok = in && fread(in, 1, size, f) == size; fclose(f); const D pe = ok && size > 0x400 && in[0] == 'M' && in[1] == 'Z' ? rd<D>(in + 0x3c) : 0;
    if (!pe || pe + 0x200 > size || rd<D>(in + pe) != 0x4550 || rd<uint16_t>(in + pe + 4) != 0x8664) { fprintf(stderr, "win: %s can't be read\n", path); free(in); return false; }
    uint8_t* o = in + pe + 24; const D image = rd<D>(o + 56), head = rd<D>(o + 60); const int sections = rd<uint16_t>(in + pe + 6); uint8_t* sec = o + rd<uint16_t>(in + pe + 20); D* dir = (D*)(o + 112);
    const size_t whole = (image + 48 * 16 + 0xffff) & ~(size_t)0xffff; uint8_t* b = (uint8_t*)clr_mmap(0, whole, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANON, -1, 0); if (b == MAP_FAILED) { fprintf(stderr, "win: no memory for %s\n", name); free(in); return false; }
    memcpy(b, in, head); int gs = 0, lost = 0;
    for (int i = 0; i < sections; i++) { uint8_t* s = sec + i * 40; const D vs = rd<D>(s + 8), va = rd<D>(s + 12), rs = rd<D>(s + 16), ro = rd<D>(s + 20), n = rs < vs ? rs : vs; if ((size_t)va + n > image || (size_t)ro + n > size) { free(in); return false; } memcpy(b + va, in + ro, n); if (rd<D>(s + 36) & 0x20000000) { const int c = patch_gs(b + va, n, b + ((image + 15) & ~15u)); if (c < 0) { free(in); return false; } gs += c; } }
    const U delta = (U)b - rd<U>(o + 24); D va[16][2]; memcpy(va, dir, sizeof va); const D entry = rd<D>(o + 16); free(in);
    for (D at = va[5][0], end = at + va[5][1]; at < end && rd<D>(b + at + 4);) { const D page = rd<D>(b + at), n = rd<D>(b + at + 4); for (D i = 8; i < n; i += 2) { const uint16_t v = rd<uint16_t>(b + at + i); if (v >> 12 == 10) rd<U>(b + page + (v & 4095)) += delta; } at += n; }
    for (D* d = (D*)(b + va[1][0]); va[1][0] && d[3]; d += 5) {
        const char* from = (char*)b + d[3]; U *look = (U*)(b + (d[0] ? d[0] : d[4])), *to = (U*)(b + d[4]);
        for (; *look; look++, to++) { char num[16]; const char* n; if (*look >> 63) { snprintf(num, sizeof num, "#%u", (unsigned)(*look & 0xffff)); n = num; } else n = (char*)b + (D)*look + 2; void* v = 0;
            for (const WinReplace* r = replace; r && r->name; r++) if (!strcmp(r->name, n)) v = r->function; if (!v) v = win_function(from, n); if (!v) v = known(n);
            if (!v) { uint8_t* p = room(32); const char* keep = strdup(n); p[0] = 0x48; p[1] = 0xb9; memcpy(p + 2, &keep, 8); p[10] = 0x48; p[11] = 0xb8; void* m = (void*)missing; memcpy(p + 12, &m, 8); p[20] = 0xff; p[21] = 0xe0; v = p; if (*look >> 63 == 0 && lost++ < 10) fprintf(stderr, "win: %s asks for %s from %s\n", name, n, from); }
            *to = (U)v; } }
    Mod& m = mods[nmods]; memset(&m, 0, sizeof m); snprintf(m.name, sizeof m.name, "%s", name); m.base = b; m.size = image; m.exports = va[0][0]; m.entry = (decltype(m.entry))(b + entry);
    if (va[9][0]) { U* t = (U*)(b + va[9][0]); m.tls_data = (uint8_t*)t[0]; m.tls_raw = (D)(t[1] - t[0]); m.tls_size = m.tls_raw + (D)t[4]; *(D*)t[2] = nmods; m.callbacks = (decltype(m.callbacks))t[3]; }
    fprintf(stderr, "win: %s at %p, %d thread reads changed, %d functions missing\n", name, b, gs, lost);
    win_enter(); Teb* t = teb(); const int me_i = nmods; tls_block(t, me_i); if (m.callbacks) for (auto c = m.callbacks; *c; c++) (*c)(b, 1, 0); if (!m.entry(b, 1, 0)) { fprintf(stderr, "win: %s doesn't start\n", name); return false; }
    t->mods = me_i + 1; __atomic_store_n(&nmods, me_i + 1, __ATOMIC_RELEASE); return true;
}
