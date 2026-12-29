// Puts the game's trophies into the console's own trophy list and shows the console's own trophy message.
// The game (port/helper/Trophies.cs) sends this small program to the payload loader on port 9021, because a game may not write where the console keeps trophies.
// After RecompTrophy by lamarking (relay.c and watcher.c, GPL-3.0, https://github.com/cptlamarca/RecompTrophy). trophy_progress.c is that project's, with one fix (extra groups).
//
// JOB/job.txt: "ID SET USER"; TROPHY.UCP, trophies.txt, unlocked.txt: see Trophies.cs and trophy_progress.c; name.txt: the game's name;
// toast.txt: "TROPHY NAME" lines, the ones to show. JOB/result.txt, written last: "ID OK|ERROR SET_STATE PROGRESS_STATE SHOWN".
// Only the folders of this one set are written: /user/trophy2/nobackup/conf/SET and /user/home/USER/trophy2/nobackup/data/SET.
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#ifndef ROOT
#define ROOT ""
#endif
#ifndef JOB
#error "JOB: the folder the game writes its orders to"
#endif
#define TOAST_FOLDER JOB
static char g_set[32]; static int g_user = -1; static const char* g_progress;
#include "trophy_progress.c"
int sceNotificationSend(int user_id, bool is_logged, const char* payload);

// a copy, renamed when whole; nothing to do when the same set (by its SHA-1) is there
static const char* install_set(void)
{
    static uint8_t b[1 << 16]; uint8_t a[0x30], c[0x30]; char dir[160], to[200], tmp[220]; size_t n;
    snprintf(dir, sizeof dir, ROOT "/user/trophy2/nobackup/conf/%s", g_set); snprintf(to, sizeof to, "%s/TROPHY.UCP", dir); snprintf(tmp, sizeof tmp, "%s.tmp", to);
    FILE* in = fopen(JOB "/TROPHY.UCP", "rb"); if (!in) return "no-set"; if (fread(a, 1, sizeof a, in) != sizeof a) { fclose(in); return "no-set"; }
    FILE* old = fopen(to, "rb"); if (old) { const bool same = fread(c, 1, sizeof c, old) == sizeof c && !memcmp(a + 8, c + 8, sizeof a - 8); fclose(old); if (same) { fclose(in); return "same"; } }
    rewind(in); mkdir(dir, 0770); chmod(dir, 0770); FILE* out = fopen(tmp, "wb"); bool ok = out != NULL;
    while (ok && (n = fread(b, 1, sizeof b, in)) > 0) ok = fwrite(b, 1, n, out) == n;
    ok = ok && !ferror(in); fclose(in); if (out) ok = !fclose(out) && ok; if (ok) { chmod(tmp, 0770); ok = !rename(tmp, to); } if (!ok) remove(tmp);
    return ok ? "installed" : "set-failed";
}
static void json_text(char* out, size_t size, const char* t)
{
    size_t o = 0; for (const unsigned char* p = (const unsigned char*)t; *p && o + 2 < size; p++) { if (*p == '"' || *p == '\\') { out[o++] = '\\'; out[o++] = (char)*p; } else if (*p >= 0x20) out[o++] = (char)*p; } out[o] = 0;
}
static bool earned(const uint8_t* s, size_t size, uint32_t id)
{
    for (size_t at = FindRecord(s, size, 0x800, 0x50, 0); at; at = FindRecord(s, size, 0x800, 0x50, at + 0x60)) if (Be32(s + at + 0x10) == id) return Be32(s + at + 0x14) == 0x11;
    return false;
}
// the console's own trophy message, as a PS5 game's
static int show(const char* game, int trophy, int grade, const char* name, int percent, const int have[5])
{
    static const char* const icons[5] = { "", "trophy_grade1_platinum", "trophy_grade2_gold", "trophy_grade3_silver", "trophy_grade4_bronze" };
    char nm[256], gm[256], json[4096], at[40], icon[96]; json_text(nm, sizeof nm, name); json_text(gm, sizeof gm, game); const time_t now = time(NULL);
    strftime(at, sizeof at, "%Y-%m-%dT%H:%M:%S.000Z", gmtime(&now)); snprintf(icon, sizeof icon, "trp2://localfile/%s/trophies/%d/icon", g_set, trophy);
    snprintf(json, sizeof json,
        "{\"rawData\":{\"bundleName\":\"local:Trophy\",\"channelType\":\"Trophies\",\"isImmediate\":true,\"priority\":1,\"soundEffect\":\"%s\",\"toastOverwriteType\":\"No\",\"useCaseId\":\"NUC55\","
        "\"platformViews\":{\"previewDisabled\":{\"viewData\":{\"icon\":{\"parameters\":{\"icon\":\"trophies\"},\"type\":\"Predefined\"},\"message\":{\"body\":\"Trophy earned!\"}}}},"
        "\"viewData\":{\"icon\":{\"parameters\":{\"url\":\"%s\"},\"type\":\"Url\"},\"message\":{\"body\":\"\xEF\xA3\xA1 %s\"},"
        "\"parameters\":{\"game\":{\"progressText\":\"%d%%\",\"trophySetIcon\":\"trp2://localfile/%s/icon\",\"trophySetName\":\"%s\",\"unlockedBronze\":%d,\"unlockedGold\":%d,\"unlockedPlatinum\":%d,\"unlockedSilver\":%d},"
        "\"label\":{\"earned\":\"Earned\",\"progress\":\"Total trophy progress\"},\"secondaryText\":\"%s\",\"trophy\":{\"gradeIcon\":\"%s\",\"name\":\"%s\",\"uri\":\"%s\"},\"useCaseId\":\"NUC55\"},"
        "\"subMessage\":{\"body\":\"Trophy earned!\"}},\"viewTemplateType\":\"InteractiveToastTrophy\"},\"createdDateTime\":\"%s\",\"localNotificationId\":\"%ld%d\"}",
        grade == 1 ? "psfx_platinum_trophy_toast" : "psfx_trophy_toast", icon, nm, percent, g_set, gm, have[4], have[2], have[1], have[3], gm, icons[grade], nm, icon, at, (long)now, trophy);
    return sceNotificationSend(0xFE, true, json);
}
static int toasts(void)
{
    static uint8_t s[TRP_MAX]; char path[200], game[256] = "", line[300]; int grade[128] = { 0 }, have[5] = { 0 }, sum = 0, all = 0, shown = 0; static const int points[5] = { 0, 300, 90, 30, 15 };
    snprintf(path, sizeof path, ROOT "/user/home/%08x/trophy2/nobackup/data/%s/TRPTITLE.DAT", (unsigned)g_user, g_set); const size_t size = ReadTrophyFile(path, s); if (!size) return 0;
    FILE* f = fopen(JOB "/trophies.txt", "r"); if (!f) return 0; unsigned id, g, hid; int plat;
    while (fscanf(f, "%u %u %u %d", &id, &g, &hid, &plat) == 4) if (id < 128 && g >= 1 && g <= 4) { grade[id] = (int)g; all += points[g]; if (earned(s, size, id)) { have[g]++; sum += points[g]; } }
    fclose(f); f = fopen(JOB "/name.txt", "r"); if (f) { if (!fgets(game, sizeof game, f)) game[0] = 0; game[strcspn(game, "\r\n")] = 0; fclose(f); }
    f = fopen(JOB "/toast.txt", "r"); if (!f) return 0;
    while (fgets(line, sizeof line, f)) {
        int used = 0; if (sscanf(line, "%u %n", &id, &used) < 1 || id >= 128 || !grade[id] || !earned(s, size, id)) continue; line[strcspn(line, "\r\n")] = 0;
        if (shown) sleep(4);        // one after the other
        if (show(game, (int)id, grade[id], line + used, all ? sum * 100 / all : 0, have) >= 0) shown++; }
    fclose(f); return shown;
}
int main(void)
{
    char id[64] = "?"; unsigned user = 0; FILE* f = fopen(JOB "/job.txt", "r"); if (!f) return 0;
    const bool parsed = fscanf(f, "%63s %31s %x", id, g_set, &user) == 3; fclose(f); const char* st = "bad-job"; int n = 0; bool ok = false;
    if (parsed && !strncmp(g_set, "NPWR", 4) && strlen(g_set) == 12 && !strchr(g_set, '/')) {
        g_user = (int)user; st = install_set();
        if (!strcmp(st, "same") || !strcmp(st, "installed")) { RecordTrophies(); ok = g_progress && strcmp(g_progress, "no-template") && strcmp(g_progress, "write-failed"); if (ok) n = toasts(); } }
    f = fopen(JOB "/result.tmp", "w"); if (f) { fprintf(f, "%s %s %s %s %d\n", id, ok ? "OK" : "ERROR", st, g_progress ? g_progress : "none", n); fclose(f); chmod(JOB "/result.tmp", 0666); rename(JOB "/result.tmp", JOB "/result.txt"); }
    return 0;
}
