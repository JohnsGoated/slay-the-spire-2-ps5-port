// C library functions that no system module of an app gives, for the whole program (see also the SDK's platform library).
#include <errno.h>
#include <stdint.h>
#include <sys/mman.h>
#include <sys/types.h>
void* sys_mmap(void* a, size_t n, int p, int f, int d, off_t o) { return mmap(a, n, p, f, d, o); }
int sys_munmap(void* a, size_t n) { return munmap(a, n); }
int sys_madvise(void* a, size_t n, int v) { return madvise(a, n, v); }
int sys_msync(void* a, size_t n, int f) { return msync(a, n, f); }
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
static int no(void) { errno = ENOSYS; return -1; }
int setgid(gid_t g) { return no(); }
ssize_t sendmmsg(int s, void* m, size_t n, int f) { return no(); }
ssize_t recvmmsg(int s, void* m, size_t n, int f, const struct timespec* t) { return no(); }
int mknod(const char* p, mode_t m, dev_t d) { return no(); }
int mkfifo(const char* p, mode_t m) { return no(); }
int posix_fadvise(int f, off_t o, off_t n, int a) { return 0; }
unsigned if_nametoindex(const char* n) { errno = ENXIO; return 0; }
char* if_indextoname(unsigned i, char* n) { errno = ENXIO; return 0; }
struct passwd; struct group;
int getpwnam_r(const char* n, struct passwd* p, char* b, size_t s, struct passwd** r) { *r = 0; return 0; }
int getgrgid_r(gid_t g, struct group* p, char* b, size_t s, struct group** r) { *r = 0; return 0; }
int ___mb_cur_max(void) { return 1; }
int pipe2(int* f, int flags) { if (pipe(f)) return -1; for (int i = 0; i < 2; i++) { if (flags & O_CLOEXEC) fcntl(f[i], F_SETFD, FD_CLOEXEC); if (flags & O_NONBLOCK) fcntl(f[i], F_SETFL, O_NONBLOCK); } return 0; }
char* mkdtemp(char* t) { static unsigned n; char* x = t + strlen(t) - 6; if (x < t || strcmp(x, "XXXXXX")) { errno = EINVAL; return 0; }
    for (int i = 0; i < 1000; i++) { unsigned v = (unsigned)time(0) * 2654435761u + __atomic_add_fetch(&n, 40503, __ATOMIC_RELAXED); for (int k = 0; k < 6; k++, v /= 26) x[k] = 'a' + v % 26; if (!mkdir(t, 0700)) return t; if (errno != EEXIST) return 0; } return 0; }
time_t timegm(struct tm* t) { long y = t->tm_year + 1900L, m = t->tm_mon + 1; y -= m <= 2; long era = (y >= 0 ? y : y - 399) / 400; unsigned yoe = (unsigned)(y - era * 400), doy = (153u * (unsigned)(m + (m > 2 ? -3 : 9)) + 2) / 5 + (unsigned)t->tm_mday - 1;
    return (era * 146097L + (long)(yoe * 365 + yoe / 4 - yoe / 100 + doy) - 719468L) * 86400L + t->tm_hour * 3600L + t->tm_min * 60L + t->tm_sec; }
// these exist in the SDK's lists, but the module behind them gives an app nothing: a call would jump to address 0
struct statfs; struct hostent; struct sockaddr;
int statfs(const char* p, struct statfs* s) { return no(); }
int fstatfs(int f, struct statfs* s) { return no(); }
int getfsstat(struct statfs* s, long n, int m) { return 0; }
int link(const char* a, const char* b) { return no(); }
int symlink(const char* a, const char* b) { return no(); }
ssize_t readlink(const char* p, char* b, size_t n) { struct stat s; if (!stat(p, &s)) errno = EINVAL; return -1; }   // nothing here is a link
int lutimes(const char* p, const struct timeval* t) { return 0; }
int lchflags(const char* p, unsigned long f) { return 0; }
long pathconf(const char* p, int n) { errno = EINVAL; return -1; }
int ptrace(int r, pid_t p, char* a, int d) { return no(); }
int isatty(int f) { errno = ENOTTY; return 0; }
const char* gai_strerror(int e) { return "name lookup failed"; }
struct hostent* gethostbyname(const char* n) { return 0; }
int getnameinfo(const struct sockaddr* a, unsigned l, char* h, size_t hn, char* s, size_t sn, int f) { return 8; }
void* kvm_openfiles(const char* a, const char* b, const char* c, int f, char* e) { return 0; } int kvm_getswapinfo(void* k, void* s, int n, int f) { return -1; } int kvm_close(void* k) { return 0; }
pid_t fork(void) { return no(); } pid_t setsid(void) { return no(); }
int mkstemp(char* t) { static unsigned n; char* x = t + strlen(t) - 6; if (x < t || strcmp(x, "XXXXXX")) { errno = EINVAL; return -1; }
    for (int i = 0; i < 1000; i++) { unsigned v = (unsigned)time(0) * 2654435761u + __atomic_add_fetch(&n, 40503, __ATOMIC_RELAXED); for (int k = 0; k < 6; k++, v /= 26) x[k] = 'a' + v % 26; int f = open(t, O_RDWR | O_CREAT | O_EXCL, 0600); if (f >= 0 || errno != EEXIST) return f; } return -1; }
