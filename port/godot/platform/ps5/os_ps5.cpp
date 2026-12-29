#include "os_ps5.h"

#include "display_server_ps5.h"

#include "core/os/main_loop.h"
#include "main/main.h"

#include "scene/main/scene_tree.h"
#include "scene/main/window.h"

#include <sys/stat.h>
#include <pthread.h>
#include <signal.h>
#include <unistd.h>
#include <atomic>
#include <cstring>
#include <cstdio>

void OS_PS5::initialize() {
	OS_Unix::initialize_core();
	for (const char *d : { "", "/cache", "/tmp", "/SlayTheSpire2" }) {
		mkdir((data + d).utf8().get_data(), 0777);
	}
	AudioDriverManager::add_driver(&audio_driver);
	DisplayServerPS5::register_ps5_driver();
}

void OS_PS5::initialize_joypads() {
	joypad = memnew(JoypadPS5);
}

void OS_PS5::delete_main_loop() {
	if (main_loop) {
		memdelete(main_loop);
	}
	main_loop = nullptr;
}

void OS_PS5::finalize() {
	delete_main_loop();
	if (joypad) {
		memdelete(joypad);
		joypad = nullptr;
	}
}

bool OS_PS5::_check_internal_feature_support(const String &p_feature) {
	return p_feature == "ps5" || p_feature == "pc" || p_feature == "linux" || p_feature == "linuxbsd";
}

// Libraries that are part of this program, by a piece of the file name the game asks for.
extern "C" const PS5Library ps5_libraries[];

Error OS_PS5::open_dynamic_library(const String &p_path, void *&p_library_handle, GDExtensionData *p_data) {
	const String name = p_path.get_file().to_lower();
	for (const PS5Library *l = ps5_libraries; l->name; l++) {
		if (name.contains(l->name)) {
			p_library_handle = const_cast<PS5Library *>(l);
			if (p_data && p_data->r_resolved_path) {
				*p_data->r_resolved_path = p_path;
			}
			return OK;
		}
	}
	fprintf(stderr, "ps5: library not available: %s\n", p_path.utf8().get_data());
	return ERR_FILE_NOT_FOUND;
}

Error OS_PS5::get_dynamic_library_symbol_handle(void *p_library_handle, const String &p_name, void *&p_symbol_handle, bool p_optional) {
	const PS5Library *l = static_cast<const PS5Library *>(p_library_handle);
	p_symbol_handle = l && p_name == l->entry ? l->function : nullptr;
	return p_symbol_handle ? OK : ERR_CANT_RESOLVE;
}

Dictionary OS_PS5::get_memory_info() const {
	Dictionary d;
	const int64_t all = int64_t(12) << 30, used = get_static_memory_usage();
	d["physical"] = all;
	d["free"] = all - used;
	d["available"] = all - used;
	d["stack"] = int64_t(2) << 20;
	return d;
}

extern "C" int32_t sceKernelAvailableDirectMemorySize(int64_t from, int64_t to, size_t align, int64_t *start, size_t *size);
extern "C" int64_t sceKernelGetDirectMemorySize();

// All memory the console still has for this app, in MB.
static int free_memory() {
	size_t sum = 0;
	const int64_t end = sceKernelGetDirectMemorySize();
	for (int64_t at = 0; at < end;) {
		int64_t start = 0;
		size_t size = 0;
		if (sceKernelAvailableDirectMemorySize(at, end, 0x4000, &start, &size) || !size) {
			break;
		}
		sum += size;
		at = start + size;
	}
	return int(sum >> 20);
}

// For tests: a file /app0/user/shot asks for a picture of the screen, /app0/user/shot.jpg.
static void picture() {
	static int n = 0;
	if (++n % 30 || access("/app0/user/shot", F_OK)) {
		return;
	}
	unlink("/app0/user/shot");
	SceneTree *tree = SceneTree::get_singleton();
	Ref<Image> image = tree && tree->get_root() ? tree->get_root()->get_texture()->get_image() : Ref<Image>();
	if (image.is_valid()) {
		image->convert(Image::FORMAT_RGB8);
		fprintf(stderr, "ps5: picture %dx%d: %d\n", image->get_width(), image->get_height(), (int)image->save_jpg("/app0/user/shot-part.jpg", 0.85));
		rename("/app0/user/shot-part.jpg", "/app0/user/shot.jpg");
	}
}

// For tests (PS5_PROFILE=1): looks at the main thread once a millisecond while a frame takes too long and writes the call addresses to /app0/user/prof.txt.
namespace {
struct Sample { uint32_t frame; uint64_t ip[14]; };
Sample samples[60000];
std::atomic<uint32_t> sample_count, frame_number;
std::atomic<uint64_t> frame_start;
pthread_t main_thread;
char *stack_low, *stack_high;

void on_sample(int, siginfo_t *, void *context) { // the console's register layout, as in crashreport.cpp
	const uint32_t i = sample_count.load();
	if (i >= 60000) {
		return;
	}
	Sample &s = samples[i];
	s.frame = frame_number;
	uint64_t ip, bp, sp;
	memcpy(&ip, (char *)context + 0xE0, 8);
	memcpy(&bp, (char *)context + 0x88, 8);
	memcpy(&sp, (char *)context + 0xF8, 8);
	int n = 0;
	s.ip[n++] = ip;
	while (n < 14 && bp > sp && bp < (uint64_t)stack_high - 16 && !(bp & 7)) {
		const uint64_t *f = (const uint64_t *)bp;
		s.ip[n++] = f[1];
		if (f[0] <= bp) {
			break;
		}
		bp = f[0];
	}
	while (n < 14) {
		s.ip[n++] = 0;
	}
	sample_count = i + 1;
}

void *watch(void *) {
	uint32_t written = 0, frame = 0;
	FILE *out = fopen("/app0/user/prof.txt", "w");
	while (out) {
		usleep(1000);
		const uint64_t now = OS::get_singleton()->get_ticks_usec();
		if (now - frame_start > 20000) {
			pthread_kill(main_thread, SIGPROF);
			frame = frame_number;
		} else if (written < sample_count && frame != frame_number) {
			for (; written < sample_count; written++) {
				const Sample &s = samples[written];
				fprintf(out, "%u", s.frame);
				for (uint64_t ip : s.ip) {
					fprintf(out, " %llx", (unsigned long long)ip);
				}
				fputc('\n', out);
			}
			fflush(out);
		}
	}
	return nullptr;
}
} // namespace

extern "C" int ps5host_helper();

void OS_PS5::run() {
	if (!main_loop) {
		return;
	}
	ps5host_helper();
	main_loop->initialize();
	if (getenv("PS5_PROFILE")) {
		stack_high = (char *)__builtin_frame_address(0) + 65536;
		main_thread = pthread_self();
		frame_start = get_ticks_usec();
		struct sigaction a = {};
		a.sa_sigaction = on_sample;
		a.sa_flags = SA_SIGINFO | SA_RESTART;
		fprintf(stderr, "ps5: profile %d\n", sigaction(SIGPROF, &a, nullptr));
		pthread_t t;
		pthread_create(&t, nullptr, watch, nullptr);
	}
	uint64_t since = get_ticks_msec(), frames = 0, busy = 0, worst = 0;
	while (true) {
		const uint64_t a = get_ticks_usec();
		frame_start = a;
		frame_number++;
		DisplayServer::get_singleton()->process_events();
		if (joypad) {
			joypad->process();
		}
		if (Main::iteration()) {
			break;
		}
		picture();
		const uint64_t used = get_ticks_usec() - a, now = get_ticks_msec();
		frames++;
		busy += used;
		worst = MAX(worst, used);
		if (now - since >= 10000) {
			fprintf(stderr, "ps5: %.1f fps, frame %.1f ms on average, %.1f ms at worst, %d MB free\n", frames * 1000.0 / (now - since), busy / 1000.0 / frames, worst / 1000.0, free_memory());
			since = now;
			frames = busy = worst = 0;
		}
	}
	main_loop->finalize();
}
