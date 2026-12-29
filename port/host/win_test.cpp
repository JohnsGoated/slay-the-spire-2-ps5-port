// Linux test of win_lib.cpp and game_libs.cpp's FMOD part: loads the game's Windows libraries, plays events from the game's own banks and measures what the console would play. usage: win_test <folder with the banks>; PS5_GAME_DATA as in the app
#include "game_libs.cpp"
#include <sys/mman.h>
static FILE* wav; static unsigned blocks;
extern "C" { void* clr_mmap(void* a, size_t n, int p, int f, int d, off_t o) { return mmap(a, n, p, f, d, o); }
int sceUserServiceInitialize(const void*) { return 0; } int sceAudioOutInit(void) { return 0; } int sceAudioOutOpen(int, int, int, unsigned, unsigned, unsigned) { return 1; } int sceAudioOutClose(int) { return 0; }
int sceAudioOutOutput(int, const void* p) { if (wav) fwrite(p, 4, 256, wav); blocks++; usleep(256 * 1000000 / 48000 / 4); return 0; } }
int main(int, char** v) {
    const bool spine = load(ADDON("spine_godot")); printf("spine %d entry %p\n", spine, win_function(ADDON("spine_godot"), "spine_godot_library_init"));
    if (!load("fmod.dll") || !load("fmodstudio.dll") || !load(ADDON("GodotFmod"), own_start)) return 1; wav = fopen("/tmp/fmod.raw", "wb");
    void* s = 0; printf("create %d\n", fmod("FMOD_Studio_System_Create", &s, 0x00020306u)); if (studio_init(s, 256, 0, 0, 0)) return 2;
    void* b[4]; for (int i = 0; i < 4; i++) { const char* n[] = {"Master.bank", "Master.strings.bank", v[2], v[3]}; char p[300]; snprintf(p, 300, "%s/%s", v[1], n[i]); FILE* f = fopen(p, "rb"); if (!f) { printf("no %s\n", p); return 3; } fseek(f, 0, SEEK_END); int z = ftell(f); rewind(f); void* m = malloc(z + 64); fread(m, 1, z, f); fclose(f); printf("bank %s: %d\n", n[i], fmod("FMOD_Studio_System_LoadBankMemory", s, m, z, 0, 0u, &b[i])); }
    int played = 0; for (int k = 2; k < 4; k++) { void* e[4000]; int n = 0; fmod("FMOD_Studio_Bank_GetEventList", b[k], (void**)e, 4000, &n); printf("%d events\n", n); fmod("FMOD_Studio_Bank_LoadSampleData", b[k]);
        for (int i = 0; i < n && i < 3; i++) { char p[300]; int m; void* in = 0; fmod("FMOD_Studio_EventDescription_GetPath", e[i], (char*)p, 300, &m); int a = fmod("FMOD_Studio_EventDescription_CreateInstance", e[i], &in), q = a ? a : fmod("FMOD_Studio_EventInstance_Start", in); printf("play %s: %d\n", p, q); played += !q; } }
    for (int i = 0; i < 200; i++) { fmod("FMOD_Studio_System_Update", s); usleep(10000); }
    printf("release %d, blocks %u, events %d\n", fmod("FMOD_Studio_System_Release", s), blocks, played); fclose(wav); FILE* f = fopen("/tmp/fmod.raw", "rb"); short x[2048]; size_t n, t = 0; int peak = 0; double sum = 0; while ((n = fread(x, 2, 2048, f)) > 0) for (size_t i = 0; i < n; i++) { int a = abs(x[i]); if (a > peak) peak = a; sum += (double)x[i] * x[i]; t++; } printf("%.1f s of sound, peak %d, average level %.0f\n", t / 96000.0, peak, sqrt(sum / (t ? t : 1)));
}
