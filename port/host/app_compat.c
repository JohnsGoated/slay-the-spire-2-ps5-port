// What .NET needs that neither the app's system modules nor the SDK's platform library give.
#include <errno.h>
#include <grp.h>
#include <link.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
int waitid(idtype_t t, id_t i, siginfo_t* s, int o) { errno = ENOSYS; return -1; }
struct group* getgrent(void) { return 0; } int setgrent(void) { return 0; } void endgrent(void) {}
pid_t fork(void) { errno = ENOSYS; return -1; } pid_t vfork(void) { errno = ENOSYS; return -1; }
// One image: this program. The unwinder wants its load address, code range and the table of unwind entries, which the link script marks.
extern const char __ehdr_start[] __attribute__((weak, visibility("hidden"))); extern const char __eh_frame_hdr_start[] __attribute__((visibility("hidden"))), __eh_frame_hdr_end[] __attribute__((visibility("hidden")));
extern const char __text_start[] __attribute__((visibility("hidden"))), __text_end[] __attribute__((visibility("hidden"))), __image_base[] __attribute__((visibility("hidden")));
int dl_iterate_phdr(int (*f)(struct dl_phdr_info*, size_t, void*), void* data) {
    static Elf64_Phdr p[2]; struct dl_phdr_info i; memset(&i, 0, sizeof i); const uintptr_t base = (uintptr_t)__image_base;
    p[0].p_type = PT_LOAD; p[0].p_flags = PF_R | PF_X; p[0].p_vaddr = (uintptr_t)__text_start - base; p[0].p_memsz = __text_end - __text_start; p[0].p_filesz = p[0].p_memsz;
    p[1].p_type = PT_GNU_EH_FRAME; p[1].p_flags = PF_R; p[1].p_vaddr = (uintptr_t)__eh_frame_hdr_start - base; p[1].p_memsz = p[1].p_filesz = __eh_frame_hdr_end - __eh_frame_hdr_start;
    i.dlpi_addr = base; i.dlpi_name = ""; i.dlpi_phdr = p; i.dlpi_phnum = 2; return f(&i, sizeof i, data);
}
