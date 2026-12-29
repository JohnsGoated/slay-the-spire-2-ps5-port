// The game's Spine and FMOD add-ons, run from the player's own Windows copy (see win_lib.cpp). The engine's interface for add-ons is translated both ways here,
// and FMOD's mix goes to the console's sound output.
#include "core/extension/gdextension_interface.h"
#include "ps5_library.h"
#include "win_lib.h"
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define WIN __attribute__((ms_abi))
extern "C" { int sceUserServiceInitialize(const void*); int sceAudioOutInit(void); int sceAudioOutOpen(int, int, int, unsigned, unsigned, unsigned); int sceAudioOutOutput(int, const void*); int sceAudioOutClose(int); }

// ---- the engine's interface. Orders with functions in them get functions that can be called from here.
static GDExtensionInterfaceGetProcAddress engine;
#define ENGINE(name) ((name##_t)real(#name))
static void* real(const char* n) { return (void*)engine(n); }
template <class T> static void turn(T& f) { f = (T)win_callable((void*)f); }
template <class T> static T class_info(const T* in) {
    T i = *in; turn(i.set_func); turn(i.get_func); turn(i.get_property_list_func); turn(i.free_property_list_func); turn(i.property_can_revert_func); turn(i.property_get_revert_func); turn(i.notification_func); turn(i.to_string_func); turn(i.reference_func); turn(i.unreference_func); turn(i.create_instance_func); turn(i.free_instance_func);
    i.get_virtual_func = (decltype(i.get_virtual_func))win_callable_giving_function((void*)i.get_virtual_func); return i;
}
template <class T> static T class_info2(const T* in) { T i = class_info(in); turn(i.validate_property_func); turn(i.recreate_instance_func); turn(i.get_virtual_call_data_func); turn(i.call_virtual_with_data_func); return i; }
typedef void (*Register)(GDExtensionClassLibraryPtr, GDExtensionConstStringNamePtr, GDExtensionConstStringNamePtr, const void*);
static void register1(GDExtensionClassLibraryPtr l, GDExtensionConstStringNamePtr n, GDExtensionConstStringNamePtr p, const GDExtensionClassCreationInfo* c) { auto i = class_info(c); turn(i.get_rid_func); ((Register)real("classdb_register_extension_class"))(l, n, p, &i); }
static void register2(GDExtensionClassLibraryPtr l, GDExtensionConstStringNamePtr n, GDExtensionConstStringNamePtr p, const GDExtensionClassCreationInfo2* c) { auto i = class_info2(c); turn(i.get_rid_func); ((Register)real("classdb_register_extension_class2"))(l, n, p, &i); }
static void register3(GDExtensionClassLibraryPtr l, GDExtensionConstStringNamePtr n, GDExtensionConstStringNamePtr p, const GDExtensionClassCreationInfo3* c) { auto i = class_info2(c); turn(i.get_rid_func); ((Register)real("classdb_register_extension_class3"))(l, n, p, &i); }
static void register4(GDExtensionClassLibraryPtr l, GDExtensionConstStringNamePtr n, GDExtensionConstStringNamePtr p, const GDExtensionClassCreationInfo4* c) { auto i = class_info2(c); ((Register)real("classdb_register_extension_class4"))(l, n, p, &i); }
static void register5(GDExtensionClassLibraryPtr l, GDExtensionConstStringNamePtr n, GDExtensionConstStringNamePtr p, const GDExtensionClassCreationInfo5* c) { auto i = class_info2(c); ((Register)real("classdb_register_extension_class5"))(l, n, p, &i); }
static void method(GDExtensionClassLibraryPtr l, GDExtensionConstStringNamePtr n, const GDExtensionClassMethodInfo* c) { auto i = *c; turn(i.call_func); turn(i.ptrcall_func); ((GDExtensionInterfaceClassdbRegisterExtensionClassMethod)real("classdb_register_extension_class_method"))(l, n, &i); }
template <class T> static T callable(const T* c) { T i = *c; turn(i.call_func); turn(i.is_valid_func); turn(i.free_func); turn(i.hash_func); turn(i.equal_func); turn(i.less_than_func); turn(i.to_string_func); return i; }
static void callable1(GDExtensionUninitializedTypePtr r, GDExtensionCallableCustomInfo* c) { auto i = callable(c); static auto f = (GDExtensionInterfaceCallableCustomCreate)real("callable_custom_create"); f(r, &i); }
static void callable2(GDExtensionUninitializedTypePtr r, GDExtensionCallableCustomInfo2* c) { auto i = callable(c); turn(i.get_argument_count_func); static auto f = (GDExtensionInterfaceCallableCustomCreate2)real("callable_custom_create2"); f(r, &i); }
// asked for with nearly every call on an engine object: each class's three functions stay at one address, so their translations are kept
static const GDExtensionInstanceBindingCallbacks* binding(const GDExtensionInstanceBindingCallbacks* c) {
    struct Kept { const void* from; GDExtensionInstanceBindingCallbacks was, now; }; static Kept* kept[4096]; if (!c) return 0;
    for (unsigned h = ((uintptr_t)c >> 3 ^ (uintptr_t)c >> 12) & 4095, n = 0; n < 4096; h = (h + 1) & 4095, n++) {
        Kept* k = __atomic_load_n(&kept[h], __ATOMIC_ACQUIRE);
        if (!k) { Kept* m = new Kept{c, *c, *c}; turn(m->now.create_callback); turn(m->now.free_callback); turn(m->now.reference_callback); if (__atomic_compare_exchange_n(&kept[h], &k, m, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return &m->now; delete m; }
        if (k->from == c && !memcmp(&k->was, c, sizeof *c)) return &k->now;
    }
    fprintf(stderr, "libs: too many classes\n"); abort();
}
static void* get_binding(GDExtensionObjectPtr o, void* t, const GDExtensionInstanceBindingCallbacks* c) { static auto f = (GDExtensionInterfaceObjectGetInstanceBinding)real("object_get_instance_binding"); return f(o, t, binding(c)); }
static void set_binding(GDExtensionObjectPtr o, void* t, void* b, const GDExtensionInstanceBindingCallbacks* c) { static auto f = (GDExtensionInterfaceObjectSetInstanceBinding)real("object_set_instance_binding"); f(o, t, b, binding(c)); }
static int64_t group_task(GDExtensionObjectPtr p, GDExtensionWorkerThreadPoolGroupTask f, void* u, int n, int t, GDExtensionBool h, GDExtensionConstStringPtr d) { turn(f); return ((GDExtensionInterfaceWorkerThreadPoolAddNativeGroupTask)real("worker_thread_pool_add_native_group_task"))(p, f, u, n, t, h, d); }
static int64_t task(GDExtensionObjectPtr p, GDExtensionWorkerThreadPoolTask f, void* u, GDExtensionBool h, GDExtensionConstStringPtr d) { turn(f); return ((GDExtensionInterfaceWorkerThreadPoolAddNativeTask)real("worker_thread_pool_add_native_task"))(p, f, u, h, d); }
static void main_loop(GDExtensionClassLibraryPtr l, const GDExtensionMainLoopCallbacks* c) { auto i = *c; turn(i.startup_func); turn(i.shutdown_func); turn(i.frame_func); ((GDExtensionInterfaceRegisterMainLoopCallbacks)real("register_main_loop_callbacks"))(l, &i); }
static void add_wide(GDExtensionStringPtr s, const char16_t* w) { size_t n = 0; while (w[n]) n++; char32_t* o = (char32_t*)malloc((n + 1) * 4); size_t k = 0; for (size_t i = 0; i < n; i++) { char32_t c = w[i]; if (c >= 0xD800 && c < 0xDC00 && i + 1 < n) c = 0x10000 + ((c - 0xD800) << 10) + (w[++i] - 0xDC00); o[k++] = c; } o[k] = 0; ((GDExtensionInterfaceStringOperatorPlusEqC32str)real("string_operator_plus_eq_c32str"))(s, o); free(o); }
// scripts made by an add-on: the engine keeps the address of their list of functions, so its translation stays too
template <class T> static const T* script(const T* c) { void** o = (void**)malloc(sizeof(T)); for (size_t i = 0; i < sizeof(T) / 8; i++) o[i] = win_callable(((void* const*)c)[i]); return (T*)o; }
static void* script1(const GDExtensionScriptInstanceInfo* c, void* d) { return ((GDExtensionInterfaceScriptInstanceCreate)real("script_instance_create"))(script(c), d); }
static void* script2(const GDExtensionScriptInstanceInfo2* c, void* d) { return ((GDExtensionInterfaceScriptInstanceCreate2)real("script_instance_create2"))(script(c), d); }
static void* script3(const GDExtensionScriptInstanceInfo3* c, void* d) { return ((GDExtensionInterfaceScriptInstanceCreate3)real("script_instance_create3"))(script(c), d); }
static void editor_only() { fprintf(stderr, "libs: an editor function was called\n"); }
// what gives back one of the engine's functions
typedef void* (*Get)(uint64_t, uint64_t, uint64_t, uint64_t);
struct Giver { const char* name; Get real; }; static Giver givers[32];
template <int N> static void* give(uint64_t a, uint64_t b, uint64_t c, uint64_t d) { return win_for_windows(givers[N].real(a, b, c, d)); }
template <int... N> struct Row {}; template <int K, int... N> struct Make : Make<K - 1, K - 1, N...> {}; template <int... N> struct Make<0, N...> { static Get at(int i) { static const Get g[] = {give<N>...}; return g[i]; } };

static WIN void* proc(const char* n) {
    static const struct { const char* n; void* f; int narrow; } own[] = {
        {"classdb_register_extension_class", (void*)register1, -1}, {"classdb_register_extension_class2", (void*)register2, -1}, {"classdb_register_extension_class3", (void*)register3, -1}, {"classdb_register_extension_class4", (void*)register4, -1}, {"classdb_register_extension_class5", (void*)register5, -1},
        {"classdb_register_extension_class_method", (void*)method, -1}, {"callable_custom_create", (void*)callable1, -1}, {"callable_custom_create2", (void*)callable2, -1}, {"object_get_instance_binding", (void*)get_binding, -1}, {"object_set_instance_binding", (void*)set_binding, -1},
        {"worker_thread_pool_add_native_group_task", (void*)group_task, 5}, {"worker_thread_pool_add_native_task", (void*)task, 3}, {"register_main_loop_callbacks", (void*)main_loop, -1},
        {"string_operator_plus_eq_wcstr", (void*)add_wide, -1}, {"script_instance_create", (void*)script1, -1}, {"script_instance_create2", (void*)script2, -1}, {"script_instance_create3", (void*)script3, -1}, {"editor_register_get_classes_used_callback", (void*)editor_only, -1}};
    static const struct { const char* n; int narrow; } bytes[] = {{"print_error", 4}, {"print_error_with_message", 5}, {"print_warning", 4}, {"print_warning_with_message", 5}, {"print_script_error", 4}, {"print_script_error_with_message", 5}, {"variant_duplicate", 2}, {"string_new_with_utf16_chars_and_len2", 3}, {"string_name_new_with_latin1_chars", 2}, {"classdb_register_extension_class_integer_constant", 5}};
    static const char* const gives[] = {"variant_get_ptr_operator_evaluator", "variant_get_ptr_builtin_method", "variant_get_ptr_constructor", "variant_get_ptr_destructor", "variant_get_ptr_setter", "variant_get_ptr_getter", "variant_get_ptr_indexed_setter", "variant_get_ptr_indexed_getter", "variant_get_ptr_keyed_setter", "variant_get_ptr_keyed_getter", "variant_get_ptr_keyed_checker", "variant_get_ptr_utility_function", "variant_get_ptr_internal_getter", "get_variant_from_type_constructor", "get_variant_to_type_constructor"};
    static const char* const wide[][2] = {{"string_new_with_wide_chars", "string_new_with_utf16_chars"}, {"string_new_with_wide_chars_and_len", "string_new_with_utf16_chars_and_len"}, {"string_new_with_wide_chars_and_len2", "string_new_with_utf16_chars_and_len"}, {"string_to_wide_chars", "string_to_utf16_chars"}};   // Windows' wide letters have 16 bits
    if (!n) return 0; if (!strcmp(n, "get_proc_address")) return (void*)proc; for (auto& w : wide) if (!strcmp(n, w[0])) n = w[1];
    void* f = real(n); if (!f) return 0;
    for (auto& o : own) if (!strcmp(n, o.n)) return win_for_windows(o.f, o.narrow);
    for (int i = 0; i < (int)(sizeof gives / sizeof *gives); i++) if (!strcmp(n, gives[i])) { givers[i].real = (Get)f; return win_for_windows((void*)Make<32>::at(i)); }
    int narrow = -1; for (auto& b : bytes) if (!strcmp(n, b.n)) narrow = b.narrow; return win_for_windows(f, narrow);
}
static GDExtensionBool start(void* entry, GDExtensionInterfaceGetProcAddress p, GDExtensionClassLibraryPtr l, GDExtensionInitialization* i) {
    engine = p; auto f = (uint64_t (*)(void*, void*, void*))win_callable(entry); const bool ok = f((void*)proc, l, i) & 0xff; if (ok) { turn(i->initialize); turn(i->deinitialize); } return ok;
}
// the libraries lie beside the game's pack, one folder above its programs
static bool load(const char* n, const WinReplace* r = 0) { const char* d = getenv("PS5_GAME_DATA"); char p[1024]; snprintf(p, sizeof p, "%s", d ? d : "/app0/game/data"); char* e = strrchr(p, '/'); if (!e) return false; snprintf(e, sizeof p - (e - p), "/%s", n); return win_load(p, r); }

// ---- the sound output, as an FMOD output plug-in: FMOD mixes when asked, on this thread
struct State { void* data; int (WIN *read)(State*, void*, unsigned); };
static int port = -1, block = 512; static volatile bool playing; static pthread_t thread;
static void* play(void* p) {   // FMOD gives only its whole block at a time; the console takes 256 samples a call and reads them until the call after
    State* s = (State*)p; static float mix[8192]; static int16_t out[2][8192]; unsigned k = 0; float top = 0; int since = 0, notes = 0; auto read = (int (*)(State*, void*, uint64_t))win_callable((void*)s->read);
    while (playing) {
        if ((since += block) >= 48000 * 20) { if (notes++ < 30) fprintf(stderr, "fmod: loudest sound in 20 s: %.3f of 1\n", top); top = 0; since = 0; }
        int16_t* o = out[k ^= 1]; if ((int)read(s, mix, block)) memset(mix, 0, sizeof mix);
        for (int i = 0; i < block * 2; i++) { if (mix[i] > top) top = mix[i]; const float v = mix[i] * 32767.0f; o[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }
        for (int i = 0; i < block; i += 256) if (sceAudioOutOutput(port, o + i * 2) < 0) usleep(5000);
    }
    return 0;
}
static WIN int o_num(State*, int* n) { *n = 1; return 0; }
static WIN int o_info(State*, int, char* name, int len, void* guid, int* rate, int* mode, int* ch) { if (name && len > 0) snprintf(name, len, "PS5"); if (guid) memset(guid, 0, 16); if (rate) *rate = 48000; if (mode) *mode = 3; if (ch) *ch = 2; return 0; }   // 3: stereo
static WIN int o_init(State*, int, unsigned, int* rate, int* mode, int* ch, int* format, int length, int*, int*, void*) { if (length < 256 || length > 4096 || length % 256) return 31; block = length; sceUserServiceInitialize(0); sceAudioOutInit(); port = sceAudioOutOpen(0xFF, 0, 0, 256, 48000, 1); fprintf(stderr, "fmod: sound port 0x%08x\n", (unsigned)port); if (port < 0) return 51; *rate = 48000; *mode = 3; *ch = 2; *format = 5; return 0; }   // 5: float samples
static WIN int o_start(State* s) { playing = true; pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a, 1 << 20); int r = pthread_create(&thread, &a, play, s); pthread_attr_destroy(&a); if (r) playing = false; return r ? 28 : 0; }
static WIN int o_stop(State*) { if (playing) { playing = false; pthread_join(thread, 0); } return 0; }
static WIN int o_close(State* s) { o_stop(s); if (port >= 0) sceAudioOutClose(port); port = -1; return 0; }
struct Output { unsigned api; const char* name; unsigned version, method; void *num, *info, *init, *start, *stop, *close, *update, *handle, *mixer, *rest[8]; };
static const Output output = {5, "PS5", 0x00010000, 0, (void*)o_num, (void*)o_info, (void*)o_init, (void*)o_start, (void*)o_stop, (void*)o_close, 0, 0, 0, {}};
template <class... A> static int fmod(const char* n, A... a) { void* f = win_function(0, n); return f ? ((int (WIN *)(A...))f)(a...) : -1; }
static WIN int studio_init(void* studio, int channels, unsigned studio_flags, unsigned flags, void* extra) {
    void* core = 0; unsigned h = 0; const int a = fmod("FMOD_Studio_System_GetCoreSystem", studio, &core), b = a ? -1 : fmod("FMOD_System_RegisterOutput", core, &output, &h), c = b ? -1 : fmod("FMOD_System_SetOutputByPlugin", core, h);
    const int r = fmod("FMOD_Studio_System_Initialize", studio, channels, studio_flags & ~1u, flags, extra);                       // 1: live update, needs the network
    fprintf(stderr, "fmod: core %d, output added %d, chosen %d, started %d\n", a, b, c, r); return r;
}
static const WinReplace own_start[] = {{"?initialize@System@Studio@FMOD@@QEAA?AW4FMOD_RESULT@@HIIPEAX@Z", (void*)studio_init}, {0, 0}};
#define ADDON(n) "lib" n ".windows.template_release.x86_64.dll"
static GDExtensionBool fmod_start(GDExtensionInterfaceGetProcAddress p, GDExtensionClassLibraryPtr l, GDExtensionInitialization* i) { static const bool ok = load("fmod.dll") && load("fmodstudio.dll") && load(ADDON("GodotFmod"), own_start); return ok && start(win_function(ADDON("GodotFmod"), "fmod_library_init"), p, l, i); }
static GDExtensionBool spine_start(GDExtensionInterfaceGetProcAddress p, GDExtensionClassLibraryPtr l, GDExtensionInitialization* i) { static const bool ok = load(ADDON("spine_godot")); return ok && start(win_function(ADDON("spine_godot"), "spine_godot_library_init"), p, l, i); }
extern "C" const PS5Library ps5_libraries[] = {{"godotfmod", "fmod_library_init", (void*)fmod_start}, {"spine_godot", "spine_godot_library_init", (void*)spine_start}, {0, 0, 0}};
