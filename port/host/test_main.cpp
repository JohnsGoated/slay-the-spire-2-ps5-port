// The .NET test app: runs the Harmony checks inside a home screen app and writes /app0/log.txt.
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>
extern "C" int ps5host_main(int, char**); extern "C" int sceSystemServiceHideSplashScreen(void); extern "C" void ms_tls_check(int); extern "C" int app_log_open(const char*); extern "C" void app_note(const char*);
int main() { int f = app_log_open("/app0/log.txt"); app_note("app started\n"); mkdir("/app0/user", 0777); printf("log file %d\n", f); sceSystemServiceHideSplashScreen(); ms_tls_check(0); app_note("thread variables checked\n"); char* a[] = {(char*)"clr", 0}; int r = ps5host_main(1, a); printf("host returned %d\n", r); _exit(0); }
