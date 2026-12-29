// The player's files. In the app's folder every file operation takes the console 5 to 20 ms, in its own storage (/download0) almost nothing.
// So the game works in /download0/user, and one thread copies each change to the folders a player can reach:
//   /app0/saves          the save folder (as in the PC's %APPDATA%\SlayTheSpire2\steam\<number>)
//   /app0/user/<game>    everything else (mod settings, statistics)
// The list ".synced" says how both sides looked when they were last equal. What differs from it at the start was changed on that side
// (a save put in by the player, or play that a crash kept from being copied) and goes to the other; if both changed, the newer one wins.
#include "user_mirror.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <vector>

extern "C" void app_log_copy();

namespace {
struct Side {
	long long size = -1, time = 0; // time in seconds; size -1: not there
	long nsec = 0;
	bool operator==(const Side &o) const { return size == o.size && time == o.time && nsec == o.nsec; }
	bool operator!=(const Side &o) const { return !(*this == o); }
};
struct Entry {
	Side work, store;
};
typedef std::map<std::string, Side> Files;

std::string work_root, store_root, saves_root;
const std::string SAVES = "default/1/";
std::map<std::string, Entry> synced;
std::mutex lock;
std::atomic<bool> active{ false };
int failures = 0;

Side look(const std::string &p) {
	struct stat s;
	Side r;
	if (!stat(p.c_str(), &s) && S_ISREG(s.st_mode)) {
		r.size = s.st_size;
		r.time = s.st_mtim.tv_sec;
		r.nsec = s.st_mtim.tv_nsec;
	}
	return r;
}
std::string store_path(const std::string &p) {
	return p.compare(0, SAVES.size(), SAVES) == 0 ? saves_root + "/" + p.substr(SAVES.size()) : store_root + "/" + p;
}
bool skipped(const std::string &n) {
	return n == ".synced" || n == "readme.txt" || (n.size() > 9 && n.compare(n.size() - 9, 9, ".port-new") == 0);
}
bool list(const std::string &dir, const std::string &prefix, Files &out, int depth = 0) {
	DIR *d = opendir(dir.c_str());
	if (!d) {
		return errno == ENOENT;
	}
	bool ok = true;
	std::vector<std::string> dirs;
	while (dirent *e = readdir(d)) {
		const std::string n = e->d_name;
		if (n == "." || n == ".." || skipped(n) || (prefix.empty() && (n == "logs" || n == "shader_cache" || n == "vulkan" || n == "sentry"))) { // those stay in the working storage
			continue;
		}
		struct stat s;
		if (stat((dir + "/" + n).c_str(), &s)) {
			ok = ok && errno == ENOENT;
		} else if (S_ISDIR(s.st_mode)) {
			dirs.push_back(n);
		} else if (S_ISREG(s.st_mode)) {
			Side &x = out[prefix + n];
			x.size = s.st_size;
			x.time = s.st_mtim.tv_sec;
			x.nsec = s.st_mtim.tv_nsec;
		}
	}
	closedir(d);
	for (const std::string &n : dirs) {
		ok = depth < 12 && list(dir + "/" + n, prefix + n + "/", out, depth + 1) && ok;
	}
	return ok;
}
void folders(const std::string &file) {
	for (size_t i = file.find('/', 1); i != std::string::npos; i = file.find('/', i + 1)) {
		mkdir(file.substr(0, i).c_str(), 0777);
	}
}
// Complete or not at all: under another name first, then renamed. Gives how the copy looks.
bool copy(const std::string &from, const std::string &to, Side &source, Side &made) {
	int in = open(from.c_str(), O_RDONLY);
	if (in < 0) {
		return false;
	}
	const std::string part = to + ".port-new";
	int out = open(part.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0666);
	if (out < 0) {
		folders(to);
		out = open(part.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0666);
	}
	bool ok = out >= 0;
	static char buffer[1 << 18]; // only used under the lock
	long long total = 0;
	while (ok) {
		const ssize_t n = read(in, buffer, sizeof(buffer));
		if (n <= 0) {
			ok = n == 0;
			break;
		}
		ok = write(out, buffer, n) == n;
		total += n;
	}
	close(in);
	if (out >= 0) {
		ok = !fsync(out) && ok;
		ok = !close(out) && ok;
	}
	const Side now = look(from);
	ok = ok && now == source && total == source.size; // changed meanwhile: next time
	if (ok) {
		timeval t[2] = { { (time_t)source.time, (suseconds_t)(source.nsec / 1000) }, { (time_t)source.time, (suseconds_t)(source.nsec / 1000) } };
		utimes(part.c_str(), t);
		ok = !rename(part.c_str(), to.c_str());
	}
	if (!ok && out >= 0) {
		unlink(part.c_str());
	}
	made = look(to);
	return ok && made.size == source.size;
}
void write_list() {
	const std::string p = work_root + "/.synced", n = p + ".port-new";
	FILE *f = fopen(n.c_str(), "w");
	if (!f) {
		return;
	}
	fputs("synced 1\n", f);
	for (const auto &e : synced) {
		fprintf(f, "%lld %lld %ld %lld %lld %ld %s\n", e.second.work.size, e.second.work.time, e.second.work.nsec, e.second.store.size, e.second.store.time, e.second.store.nsec, e.first.c_str());
	}
	fputs("end\n", f);
	if (!fclose(f)) {
		rename(n.c_str(), p.c_str());
	}
}
bool read_list() {
	FILE *f = fopen((work_root + "/.synced").c_str(), "r");
	if (!f) {
		return false;
	}
	char line[2048];
	bool whole = false, head = fgets(line, sizeof(line), f) && !strcmp(line, "synced 1\n");
	while (head && fgets(line, sizeof(line), f)) {
		if (!strcmp(line, "end\n")) {
			whole = true;
			break;
		}
		Entry e;
		int at = 0;
		line[strcspn(line, "\n")] = 0;
		if (sscanf(line, "%lld %lld %ld %lld %lld %ld %n", &e.work.size, &e.work.time, &e.work.nsec, &e.store.size, &e.store.time, &e.store.nsec, &at) == 6 && at) {
			synced[line + at] = e;
		}
	}
	fclose(f);
	if (!whole) {
		synced.clear();
	}
	return whole;
}
// Play to the player's folders: whatever is new, changed or gone in the working copy.
int push() {
	std::lock_guard<std::mutex> hold(lock);
	Files now;
	if (!list(work_root, "", now)) {
		return -1;
	}
	int n = 0, bad = 0;
	for (const auto &f : now) {
		auto s = synced.find(f.first);
		if (s != synced.end() && s->second.work == f.second) {
			continue;
		}
		Entry e;
		e.work = f.second;
		if (copy(work_root + "/" + f.first, store_path(f.first), e.work, e.store)) {
			synced[f.first] = e;
			n++;
		} else {
			bad++;
		}
	}
	for (auto s = synced.begin(); s != synced.end();) {
		if (now.count(s->first)) {
			++s;
			continue;
		}
		if (unlink(store_path(s->first).c_str()) && errno != ENOENT) {
			bad++;
			++s;
			continue;
		}
		s = synced.erase(s);
		n++;
	}
	if (n) {
		write_list();
	}
	if (bad && failures++ < 20) {
		fprintf(stderr, "ps5: %d files not copied to the save folder yet (error %d)\n", bad, errno);
	}
	return bad ? -1 : n;
}
void *loop(void *) {
	while (true) {
		usleep(500000);
		if (active) {
			push();
		}
		app_log_copy();
	}
	return nullptr;
}

// Accepts what people are likely to put in: the PC's whole "SlayTheSpire2" or "steam" folder, or the one with the number as its name.
// Its content becomes the save; what was there before is kept in saves-before-<n>.
std::string nested(const std::string &dir, int depth, long long &newest) {
	std::string best;
	DIR *d = opendir(dir.c_str());
	if (!d) {
		return best;
	}
	std::vector<std::string> dirs;
	while (dirent *e = readdir(d)) {
		const std::string n = e->d_name;
		if (n[0] != '.' && n.compare(0, 7, "profile") && n != "mod_data" && n != "modded" && n != "logs") {
			dirs.push_back(dir + "/" + n);
		}
	}
	closedir(d);
	for (const std::string &x : dirs) {
		long long time = -1;
		for (int i = 1; i <= 3; i++) {
			time = std::max(time, look(x + "/profile" + std::to_string(i) + "/saves/progress.save").time - 1);
		}
		if (time > newest) {
			newest = time;
			best = x;
		}
		if (depth < 3) {
			const std::string y = nested(x, depth + 1, newest);
			best = y.empty() ? best : y;
		}
	}
	return best;
}
void unpack_saves() {
	long long newest = 0;
	const std::string from = nested(saves_root, 0, newest);
	if (from.empty()) {
		return;
	}
	std::string before;
	for (int i = 1; i < 1000; i++) {
		before = saves_root + "-before-" + std::to_string(i);
		if (access(before.c_str(), F_OK)) {
			break;
		}
	}
	const std::string next = saves_root + "-new";
	const int a = rename(from.c_str(), next.c_str()), b = a ? -1 : rename(saves_root.c_str(), before.c_str()), c = b ? -1 : rename(next.c_str(), saves_root.c_str());
	fprintf(stderr, "ps5: saves found in %s: %d %d %d, what was there before is in %s\n", from.c_str(), a, b, c, before.c_str());
	if (b && !a) {
		rename(next.c_str(), from.c_str());
	} else if (c && !b) {
		rename(before.c_str(), saves_root.c_str());
	}
}
} // namespace

bool user_mirror_start(const char *p_work, const char *p_store, const char *p_saves) {
	work_root = p_work;
	store_root = p_store;
	saves_root = p_saves;
	folders(work_root + "/");
	folders(store_root + "/");
	folders(saves_root + "/");
	timeval t0, t1;
	gettimeofday(&t0, nullptr);
	{
		const std::string probe = work_root + "/.probe";
		int f = open(probe.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0666);
		if (f < 0) {
			fprintf(stderr, "ps5: no working storage (error %d), using the folder itself\n", errno);
			return false;
		}
		close(f);
		unlink(probe.c_str());
	}
	unpack_saves();
	const bool known = read_list();
	Files work, store, saves;
	if (!list(work_root, "", work) || !list(store_root, "", store) || !list(saves_root, SAVES, saves)) {
		fprintf(stderr, "ps5: could not list the save folders (error %d), using the folder itself\n", errno);
		return false;
	}
	for (auto s = store.begin(); s != store.end();) { // an older place of the saves is left alone
		s = s->first.compare(0, SAVES.size(), SAVES) == 0 ? store.erase(s) : std::next(s);
	}
	if (saves.empty()) { // the app's folder was replaced, for example by an update: the saves come back from the working storage
		for (auto s = synced.begin(); s != synced.end();) {
			s = s->first.compare(0, SAVES.size(), SAVES) == 0 ? synced.erase(s) : std::next(s);
		}
	}
	store.insert(saves.begin(), saves.end());
	std::map<std::string, int> all;
	for (const auto &x : work) {
		all[x.first];
	}
	for (const auto &x : store) {
		all[x.first];
	}
	int in = 0, out = 0, bad = 0, gone = 0;
	for (const auto &x : all) {
		const std::string &p = x.first, w = work_root + "/" + p, s = store_path(p);
		Entry e = synced.count(p) ? synced[p] : Entry(), n;
		n.work = work.count(p) ? work[p] : Side();
		n.store = store.count(p) ? store[p] : Side();
		const bool cw = n.work != e.work, cs = n.store != e.store;
		if (!cw && !cs) {
			continue;
		}
		const bool from_store = cs && (!cw || n.work.size < 0 || (n.store.size >= 0 && (n.store.time > n.work.time || (n.store.time == n.work.time && n.store.nsec >= n.work.nsec))));
		if (from_store && n.store.size < 0) { // the player took it out
			gone++;
			unlink(w.c_str());
			synced.erase(p);
		} else if (from_store) {
			const bool ok = copy(s, w, n.store, n.work);
			ok ? in++ : bad++;
			if (ok) {
				synced[p] = n;
			}
		} else if (n.work.size < 0) { // the game deleted it just before the end
			gone++;
			unlink(s.c_str());
			synced.erase(p);
		} else {
			const bool ok = copy(w, s, n.work, n.store);
			ok ? out++ : bad++;
			if (ok) {
				synced[p] = n;
			}
		}
	}
	for (auto s = synced.begin(); s != synced.end();) {
		s = all.count(s->first) ? std::next(s) : synced.erase(s);
	}
	write_list();
	gettimeofday(&t1, nullptr);
	fprintf(stderr, "ps5: saves: %d files, %d taken in, %d brought back from play, %d removed, %d failed, list %s, %ld ms\n", (int)all.size(), in, out, gone, bad, known ? "found" : "new", (long)((t1.tv_sec - t0.tv_sec) * 1000 + (t1.tv_usec - t0.tv_usec) / 1000));
	if (bad) { // for example no room: then the game must not work with half of the files
		synced.clear();
		return false;
	}
	active = true;
	return true;
}

void user_mirror_thread() { // also copies the log, so it is there without saves too
	pthread_t t;
	pthread_attr_t a;
	pthread_attr_init(&a);
	pthread_attr_setstacksize(&a, 1 << 20);
	pthread_create(&t, &a, loop, nullptr);
	pthread_attr_destroy(&a);
}

void user_mirror_finish() {
	if (active.exchange(false)) {
		int r = -1;
		for (int i = 0; i < 5 && (r = push()) != 0; i++) {
			usleep(r > 0 ? 0 : 200000);
		}
		fprintf(stderr, "ps5: saves copied: %s\n", r == 0 ? "all" : "not all, the rest follows at the next start");
	}
}
