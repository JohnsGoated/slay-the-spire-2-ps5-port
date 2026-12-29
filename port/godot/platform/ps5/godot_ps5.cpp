// Start of the app. Options for a test start can be put in /app0/args.txt, one a line; NAME=value lines there set the environment.
#include "os_ps5.h"

#include "user_mirror.h"

#include "main/main.h"

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

extern "C" void ps5host_install_crash_reporter();
extern "C" int app_log_start(const char *, const char *, const char *);
extern "C" int app_fast_storage;
extern "C" int sceUserServiceInitialize(const void *);
extern "C" int sceUserServiceGetInitialUser(int *);
extern "C" int sceSystemServiceLoadExec(const char *, const char *const *);

// The player's copy of the game: /app0/game holds what is in the PC's "Slay the Spire 2" folder, or that folder itself.
static void remove_folder(const std::string &dir) { // keeps a folder "shader_cache" in it
	if (DIR *d = opendir(dir.c_str())) {
		std::vector<std::string> names;
		while (dirent *e = readdir(d)) {
			if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..") && strcmp(e->d_name, "shader_cache")) {
				names.push_back(dir + "/" + e->d_name);
			}
		}
		closedir(d);
		for (const std::string &n : names) {
			struct stat s;
			if (!stat(n.c_str(), &s) && S_ISDIR(s.st_mode)) {
				remove_folder(n);
			} else {
				unlink(n.c_str());
			}
		}
		rmdir(dir.c_str());
	}
}
static void copy_small(const std::string &from, const std::string &to) {
	char a[8192], b[8192];
	FILE *f = fopen(from.c_str(), "rb");
	if (!f) {
		return;
	}
	const size_t n = fread(a, 1, sizeof(a), f);
	fclose(f);
	f = fopen(to.c_str(), "rb");
	const size_t m = f ? fread(b, 1, sizeof(b), f) : 0;
	if (f) {
		fclose(f);
	}
	if ((n != m || memcmp(a, b, n)) && (f = fopen(to.c_str(), "wb"))) {
		fwrite(a, 1, n, f);
		fclose(f);
	}
}
static const char *const SPINE = "libspine_godot.windows.template_release.x86_64.dll"; // the game's own animation library, run from there (win_lib.cpp)
static const char *const NOT_HERE = "PlayAdvisor"; // a mod that starts a Windows program
static bool find_game(const std::string &dir, std::string &pack, int depth = 0) {
	DIR *d = opendir(dir.c_str());
	if (!d) {
		return false;
	}
	std::vector<std::string> dirs;
	std::string data;
	bool has_pack = false;
	while (dirent *e = readdir(d)) {
		const std::string n = e->d_name;
		if (n == "SlayTheSpire2.pck") {
			has_pack = true;
		} else if (n.compare(0, 10, "data_sts2_") == 0 && !access((dir + "/" + n + "/sts2.dll").c_str(), F_OK)) {
			data = dir + "/" + n;
		} else if (n[0] != '.' && n != "mods") {
			dirs.push_back(dir + "/" + n);
		}
	}
	closedir(d);
	if (has_pack && !data.empty() && access((dir + "/" + SPINE).c_str(), F_OK)) {
		fprintf(stderr, "ps5: %s isn't the Windows version of the game, which is needed: no %s\n", dir.c_str(), SPINE);
		return false;
	}
	if (has_pack && !data.empty()) {
		pack = dir + "/SlayTheSpire2.pck";
		setenv("PS5_GAME_DATA", data.c_str(), 1);
		if (DIR *m = opendir((dir + "/mods").c_str())) { // mods that came along with the game's folder
			while (dirent *e = readdir(m)) {
				const std::string from = dir + "/mods/" + e->d_name, to = std::string("/app0/mods/") + e->d_name;
				if (e->d_name[0] != '.' && strcmp(e->d_name, NOT_HERE) && access(to.c_str(), F_OK)) {
					fprintf(stderr, "ps5: mod taken from the game's folder: %s: %d\n", e->d_name, rename(from.c_str(), to.c_str()));
				}
			}
			closedir(m);
		}
		copy_small(dir + "/release_info.json", "/app0/release_info.json"); // the game looks for it beside the program
		return true;
	}
	for (const std::string &x : dirs) {
		if (depth < 2 && find_game(x, pack, depth + 1)) {
			return true;
		}
	}
	return false;
}

int main(int argc, char *argv[]) {
	app_log_start("/app0/log.txt", "/app0/log-before.txt", "/download0/log.txt");
	fprintf(stderr, "ps5: app started\n");
	ps5host_install_crash_reporter();
	setenv("LANG", "en_US.UTF-8", 0);
	int user = -1;
	sceUserServiceInitialize(nullptr);
	if (sceUserServiceGetInitialUser(&user) >= 0 && user != -1) {
		char id[16];
		snprintf(id, sizeof(id), "%08x", unsigned(user));
		setenv("PS5_USER", id, 1); // whose trophies
	}
	mkdir("/download0/shaders", 0777); // the driver's compiled shaders; it writes there on every read too
	setenv("MESA_SHADER_CACHE_DIR", access("/download0/shaders", F_OK) ? "/app0/radv-shader-cache" : "/download0/shaders", 0);
	setenv("MESA_DISK_CACHE_DATABASE_EXCLUSIVE", "1", 0);

	static char lines[64][256];
	char *args[80];
	int n = 0, l = 0;
	if (FILE *a = fopen("/app0/args.txt", "r")) {
		while (l < 64 && fgets(lines[l], sizeof(lines[l]), a)) {
			char *s = lines[l];
			s[strcspn(s, "\r\n")] = 0;
			char *eq = strchr(s, '=');
			if (!*s || *s == '#') {
				continue;
			} else if (*s != '-' && eq && s[0] >= 'A' && s[0] <= 'Z') {
				*eq = 0;
				setenv(s, eq + 1, 1);
			} else {
				args[n++] = s;
				l++;
			}
		}
		fclose(a);
	}
	for (const char *d : { "/download0/tmp", "/app0/game", "/app0/mods", "/app0/saves", "/app0/user" }) {
		mkdir(d, 0777);
	}
	static std::string pack;
	const bool found = find_game("/app0/game", pack) || find_game("/app0", pack);
	fprintf(stderr, "ps5: game: %s, %s\n", found ? pack.c_str() : "not found", found ? getenv("PS5_GAME_DATA") : "");
	static char o1[] = "--main-pack", o2[] = "--force-steam=off", o3[] = "--rendering-method", o4[] = "mobile", o5[] = "--path", o6[] = "/app0/setup";
	if (found) {
		args[n++] = o1;
		args[n++] = pack.data();
		args[n++] = o2;
	} else { // the screen that says what goes where
		args[n++] = o5;
		args[n++] = o6;
	}
	args[n++] = o3;
	args[n++] = o4;
	static char exe[] = "/app0/eboot.bin";
	int result = 1;
	{
		OS_PS5 os;
		const char *test = getenv("PS5_TEST_PROFILE"); // for tests: a name for other saves than the player's
		const std::string store = test ? std::string("/app0/test/") + test + "/user/SlayTheSpire2" : "/app0/user/SlayTheSpire2", saves = test ? std::string("/app0/test/") + test + "/saves" : "/app0/saves", work = test ? "/download0/test" : "/download0/user";
		if (test) {
			remove_folder(work);
			if (getenv("PS5_COLD")) { // as on a new install
				remove_folder("/download0/shaders");
				remove_folder(work + "/SlayTheSpire2/shader_cache");
				mkdir("/download0/shaders", 0777);
			}
		}
		if (found && user_mirror_start((work + "/SlayTheSpire2").c_str(), store.c_str(), saves.c_str())) {
			os.data = work.c_str();
			app_fast_storage = 1;
		}
		user_mirror_thread();
		const Error err = Main::setup(exe, n, args);
		fprintf(stderr, "ps5: engine setup: %d\n", (int)err);
		if (err == OK && (result = Main::start()) == EXIT_SUCCESS) {
			os.run();
			result = os.get_exit_code();
		}
		fprintf(stderr, "ps5: ending, code %d\n", result);
		user_mirror_finish();
		fflush(nullptr);
		if (!found && result == 77) {
			sceSystemServiceLoadExec("/app0/eboot.bin", nullptr);
			sleep(5);
		}
		_exit(result); // here, while everything the other threads use still exists
	}
}
