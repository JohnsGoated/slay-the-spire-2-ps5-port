// Output and ending of the app. An app may not dup2, so whatever writes to file 1 or 2 is sent to the log file here, and _exit, which returns in an app, really ends it.
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
void app_code_readable(void);
static int s_log = -1, s_out = 1, s_err = 2; static char s_path[128];
extern ssize_t _write(int, const void*, size_t); extern int _close(int); extern int _fcntl(int, int, ...); extern int sceSystemServiceLoadExec(const char*, const char* const*);
int app_log_open(const char* path) {
    strncpy(s_path, path, sizeof s_path - 1); s_log = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_APPEND, 0666);
    freopen(path, "a", stdout); freopen(path, "a", stderr); setvbuf(stdout, 0, _IOLBF, 1 << 14); setvbuf(stderr, 0, _IOLBF, 1 << 14); s_out = fileno(stdout); s_err = fileno(stderr); app_code_readable(); return s_log;
}
// The log is written to the app's own storage, where that costs nothing, and copied to /app0/log.txt from there: now and then, and at the end.
static char s_copy[128]; static long s_copied; static int s_copying;
static void copy_file(const char* a, const char* b, long* at) {
    static char m[1 << 16]; const int i = open(a, O_RDONLY), o = open(b, O_WRONLY | O_CREAT | (*at ? O_APPEND : O_TRUNC), 0666); ssize_t n;
    if (i >= 0 && o >= 0) { lseek(i, *at, SEEK_SET); while ((n = read(i, m, sizeof m)) > 0 && _write(o, m, n) == n) *at += n; } if (i >= 0) _close(i); if (o >= 0) _close(o);
}
void app_log_copy(void) { if (!s_copy[0] || __atomic_exchange_n(&s_copying, 1, __ATOMIC_SEQ_CST)) return; copy_file(s_path, s_copy, &s_copied); __atomic_store_n(&s_copying, 0, __ATOMIC_SEQ_CST); }
int app_fast_storage; int clr_fsync(int f) { return app_fast_storage ? 0 : fsync(f); }      // the copy to the save folder does the lasting part
int app_log_start(const char* path, const char* before, const char* fast) {
    struct stat a, b; rename(path, before); if (!stat(fast, &a) && (stat(before, &b) || a.st_size != b.st_size)) { long at = 0; copy_file(fast, before, &at); }     // the end of a crashed run's log
    const int t = open(fast, O_WRONLY | O_CREAT | O_TRUNC, 0666); if (t < 0) return app_log_open(path); _close(t); strncpy(s_copy, path, sizeof s_copy - 1); return app_log_open(fast);
}
void app_note(const char* s) { if (s_log >= 0) _write(s_log, s, strlen(s)); }
ssize_t write(int f, const void* b, size_t n) { return _write((f == 1 || f == 2) && s_log >= 0 ? s_log : f, b, n); }
void app_note(const char*); static int nothing(void) { int r = open("/dev/null", O_RDONLY); return r >= 0 ? r : open("/app0/user/stdin", O_RDONLY | O_CREAT, 0666); }   // an app may not have /dev/null: an empty file does
int clr_dup(int f); int fcntl(int f, int c, ...) {
    va_list v; va_start(v, c); void* a = va_arg(v, void*); va_end(v);
    if (c == F_SETFD || c == F_GETFD) return 0;      // refused to an app, and without meaning in one: it can't start other programs
    const int out = f == 1 || f == 2 || f == s_log || f == s_out || f == s_err, in = f == 0;
    if (s_log >= 0 && (in || out)) { if (c == F_DUPFD || c == F_DUPFD_CLOEXEC) return out ? open(s_path, O_WRONLY | O_APPEND) : nothing(); if (c == F_GETFD || c == F_SETFD || c == F_SETFL) return 0; if (c == F_GETFL) return out ? O_WRONLY : O_RDONLY; }
    if (c == F_DUPFD || c == F_DUPFD_CLOEXEC) return clr_dup(f);
    int r = _fcntl(f, c, a); if (r < 0 && c == F_SETFL && errno == EACCES) {   // refused for sockets, which have their own switch for "don't wait"
        extern int setsockopt(int, int, int, const void*, unsigned); const int e = errno, v = !!((long)a & O_NONBLOCK); r = setsockopt(f, 0xffff, 0x1200, &v, sizeof v); if (r) errno = e; }
    if (r < 0) { const int e = errno; char m[80]; static int n; if (n++ < 20) { snprintf(m, sizeof m, "app: fcntl %d on file %d: error %d\n", c, f, e); app_note(m); } errno = e; } return r;
}
// Copies of a file handle for .NET. Where the console refuses one, the handle itself is counted twice: close (clr_close) then only counts down.
static int s_shared[1024];
int clr_dup(int f) {
    struct stat x = {0}, y = {0}; const int k = fstat(f, &x); if (s_log >= 0 && !fstat(s_log, &y) && ((f >= 1 && f <= 2) || (!k && x.st_ino == y.st_ino && x.st_dev == y.st_dev))) return open(s_path, O_WRONLY | O_APPEND);
    if (f == 0 || (!k && S_ISCHR(x.st_mode))) return nothing();
    const int r = dup(f); if (r >= 0) return r; if (k || f >= 1024) return -1;
    static int said; if (!said++) { char m[80]; snprintf(m, sizeof m, "app: copies of files are refused (%d), counting instead\n", errno); app_note(m); } __atomic_add_fetch(&s_shared[f], 1, __ATOMIC_SEQ_CST); return f;
}
int clr_close(int f) { if (f >= 0 && f < 1024) { int n = __atomic_load_n(&s_shared[f], __ATOMIC_SEQ_CST); while (n > 0) if (__atomic_compare_exchange_n(&s_shared[f], &n, n - 1, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) return 0; } return close(f); }
__attribute__((noreturn)) void _exit(int code) {
    char t[80]; snprintf(t, sizeof t, "app: ending with code %d\n", code); fflush(stdout); fflush(stderr); app_note(t); app_log_copy();
    snprintf(t, sizeof t, "app: end request 0x%08x\n", (unsigned)sceSystemServiceLoadExec("exit", 0)); app_note(t); app_log_copy(); sleep(5); kill(getpid(), SIGKILL); for (;;) sleep(1);
}
void _Exit(int code) { _exit(code); }
// No dynamic libraries: the program itself is the only "library", and nothing can be looked up in it by name.
static __thread const char* s_dlerr; static char s_self;
void* dlopen(const char* n, int f) { if (!n || !strcmp(n, "/app0/eboot.bin")) return &s_self; s_dlerr = "this app has no dynamic libraries"; return 0; }
void* dlsym(void* h, const char* n) { s_dlerr = "name not found"; return 0; }
int dlclose(void* h) { return 0; }
char* dlerror(void) { char* e = (char*)s_dlerr; s_dlerr = 0; return e; }
// chdir is refused as well; the current folder is remembered only so that it can be asked for (the game uses full paths).
static char s_cwd[1024] = "/app0";
char* realpath(const char*, char*);
int chdir(const char* p) { char r[1024]; struct stat s; if (!realpath(p, r) || stat(r, &s)) return -1; if (!S_ISDIR(s.st_mode)) { errno = ENOTDIR; return -1; } strcpy(s_cwd, r); return 0; }
char* getcwd(char* b, size_t n) { extern void* malloc(size_t); const size_t l = strlen(s_cwd) + 1; if (!b) b = malloc(n = n > l ? n : l); else if (n < l) { errno = ERANGE; return 0; } return strcpy(b, s_cwd); }
// Which program an address belongs to: only ever this one (.NET asks for its own path at the start).
#include <dlfcn.h>
extern const char __image_base[] __attribute__((visibility("hidden"))), __text_end[] __attribute__((visibility("hidden")));
int clr_dladdr(const void* a, Dl_info* i) { if ((const char*)a < __image_base || (const char*)a >= __text_end) return 0; i->dli_fname = "/app0/eboot.bin"; i->dli_fbase = (void*)__image_base; i->dli_sname = 0; i->dli_saddr = 0; return 1; }
// Opening files for .NET: notes what is refused; a second try goes without the flags an app has no use for.
static int s_trace = 0; static void tell(const char* w, const char* p, long a, long b, long r) { if (s_trace > 0 && s_log >= 0) { s_trace--; char m[300]; snprintf(m, sizeof m, "  %s %.150s %lx %lx = %lx\n", w, p ? p : "", a, b, r); app_note(m); } }
int clr_open(const char* p, int flags, ...) {
    va_list v; va_start(v, flags); const int mode = va_arg(v, int); va_end(v); int r = open(p, flags, mode); const int e = errno;
    if (r < 0 && (flags & O_CREAT)) { char m[300]; snprintf(m, sizeof m, "app: create %.200s, flags %x mode %o: error %d\n", p, flags, mode, e); app_note(m); }
    if (r < 0 && e != ENOENT) { const int less = flags & ~(O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK | O_NOCTTY); r = less != flags ? open(p, less, mode) : -1; static int n; if (n++ < 40) { char m[300]; snprintf(m, sizeof m, "app: open %.180s flags %x: error %d, then %d\n", p, flags, e, r < 0 ? errno : 0); app_note(m); } if (r < 0) errno = e; }
    tell("open", p, flags, mode, r); return r;
}
// Notes every file call of .NET that fails, up to a limit (missing files are normal).
#include <sys/file.h>
static int note(const char* w, const char* p, int f, long r) { if (r == -1 && errno != ENOENT) { const int e = errno; static int n; if (n++ < 60) { char m[300]; snprintf(m, sizeof m, "app: %s %.180s file %d: error %d\n", w, p ? p : "", f, e); app_note(m); } errno = e; } return 0; }
int clr_flock(int f, int op) { const int r = flock(f, op); note("flock", 0, f, r); tell("flock", 0, f, op, r); return r; }
int clr_fstat(int f, struct stat* s) { const int r = fstat(f, s); note("fstat", 0, f, r); tell("fstat", 0, f, s->st_mode, s->st_size); return r; }
int clr_stat(const char* p, struct stat* s) { const int r = stat(p, s); if (r && strstr(p, ".dll")) { char m[300]; const int e = errno; snprintf(m, sizeof m, "app: no file %.200s (%d)\n", p, e); app_note(m); errno = e; } note("stat", p, -1, r); tell("stat", p, s->st_mode, s->st_size, r); return r; }
off_t clr_lseek(int f, off_t o, int w) { const off_t r = lseek(f, o, w); note("lseek", 0, f, r); tell("lseek", 0, f, o, r); return r; }
ssize_t clr_read(int f, void* b, size_t n) { const ssize_t r = read(f, b, n); note("read", 0, f, r); return r; }
ssize_t clr_pread(int f, void* b, size_t n, off_t o) { const ssize_t r = pread(f, b, n, o); note("pread", 0, f, r); return r; }
int clr_access(const char* p, int m) { const int r = access(p, m); note("access", p, -1, r); return r; }
extern void* sys_mmap(void*, size_t, int, int, int, off_t);
void* clr_sys_mmap(void* a, size_t n, int p, int fl, int f, off_t o) { void* r = sys_mmap(a, n, p, fl, f, o); note("system mmap", 0, f, (long)r); return r; }
// The full form of a path, without links (there are none here). The system's own is refused to an app.
char* realpath(const char* p, char* out) {
    extern void* malloc(size_t); if (!p || !*p) { errno = p ? ENOENT : EINVAL; return 0; }
    char in[2300]; if (*p == '/') { if (strlen(p) >= sizeof in) { errno = ENAMETOOLONG; return 0; } strcpy(in, p); } else if (snprintf(in, sizeof in, "%s/%s", s_cwd, p) >= (int)sizeof in) { errno = ENAMETOOLONG; return 0; }
    char r[1024]; size_t n = 0; for (char* s = in; *s;) { while (*s == '/') s++; char* e = s; while (*e && *e != '/') e++; const size_t l = e - s; if (!l) break;
        if (l == 1 && *s == '.') {} else if (l == 2 && s[0] == '.' && s[1] == '.') { while (n && r[--n] != '/') {} } else { if (n + l + 2 > sizeof r) { errno = ENAMETOOLONG; return 0; } r[n++] = '/'; memcpy(r + n, s, l); n += l; } s = e; }
    if (!n) r[n++] = '/'; r[n] = 0; struct stat st; if (stat(r, &st)) return 0; if (!out && !(out = malloc(1024))) return 0; return strcpy(out, r);
}

// The console loads an app's code so that it can run but not be read. .NET copies code templates out of it, so ask for reading as well.
void app_code_readable(void) {
    extern int sceKernelMprotect(const void*, size_t, int); extern const char __text_start[], __text_end[];
    const int r = sceKernelMprotect(__text_start, ((size_t)(__text_end - __text_start) + 0x3fff) & ~(size_t)0x3fff, 5);
    if (r) { char m[80]; snprintf(m, sizeof m, "app: code stays unreadable: 0x%08x\n", (unsigned)r); app_note(m); }
}
// Making a folder that is there already: the console refuses some of them (/app0) with "not permitted"; programs expect "exists".
int mkdir(const char* p, mode_t m) {
    extern int sceKernelMkdir(const char*, unsigned short); const int r = sceKernelMkdir(p, m); if (r >= 0) return 0;
    struct stat s; const int there = !stat(p, &s), e = there && S_ISDIR(s.st_mode) ? EEXIST : r & 0xffff; if (e != EEXIST) { char x[300]; snprintf(x, sizeof x, "app: mkdir %.200s: 0x%08x, there %d mode %o\n", p, r, there, there ? s.st_mode : 0); app_note(x); } errno = e; return -1;
}
int clr_rename(const char* a, const char* b) { const int r = rename(a, b); if (r) { const int e = errno; char m[400]; snprintf(m, sizeof m, "app: rename %.150s to %.150s: error %d\n", a, b, e); app_note(m); errno = e; } return r; }
// lstat is refused to an app; nothing here is a link, so stat says the same.
int lstat(const char* p, struct stat* s) { return stat(p, s); }
// The platform's readdir leaves the length of the name out, which .NET reads.
#include <dirent.h>
struct dirent* clr_readdir(DIR* d) { struct dirent* e = readdir(d); if (e) e->d_namlen = (typeof(e->d_namlen))strlen(e->d_name); return e; }
// How much memory is free: the console doesn't tell an app, and .NET then takes it for full and cleans up all the time.
// The answer here is .NET's share (memory_mb in ps5host.conf) minus what it uses.
#include <stdlib.h>
#include <sys/sysctl.h>
int clr_sysctlbyname(const char* name, void* out, size_t* size, const void* in, size_t n) {
    extern size_t clr_mem_used(void) __attribute__((weak)); if (strncmp(name, "vm.stats.vm.v_", 14)) return sysctlbyname(name, out, size, in, n);
    size_t v = 0; if (!strcmp(name + 14, "free_count")) { const char* mb = getenv("DOTNET_PS5_MEMORY_MB"); const size_t all = (size_t)(mb && atoll(mb) > 0 ? atoll(mb) : 4096) << 20, used = clr_mem_used ? clr_mem_used() : 0; v = (all > used ? all - used : 0) / getpagesize(); }
    if (!out || !size || *size < sizeof v) { errno = EINVAL; return -1; } memcpy(out, &v, sizeof v); *size = sizeof v; return 0;
}
