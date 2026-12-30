// The game's achievements as trophies of the console. The game (0.111.1, 0.115.0) has the list, the texts, the pictures and most of the checks, but nothing happens
// when one is earned; this fills that in. The trophy set is made on the console from the player's own game, and a small program (port/trophies/trophy_relay.c)
// that goes to the payload loader on port 9021 puts it into the console's trophy list and shows the console's trophy message.
using System; using System.Collections.Generic; using System.IO; using System.Linq; using System.Net; using System.Net.Sockets; using System.Reflection; using System.Text; using System.Threading; using System.Threading.Tasks;
using Godot; using HarmonyLib; using MegaCrit.Sts2.Core.Achievements; using MegaCrit.Sts2.Core.Entities.Players; using MegaCrit.Sts2.Core.Localization; using MegaCrit.Sts2.Core.Models; using MegaCrit.Sts2.Core.Nodes.Screens.StatsScreen; using MegaCrit.Sts2.Core.Platform; using MegaCrit.Sts2.Core.Runs; using MegaCrit.Sts2.Core.Saves;

namespace Sts2Port;
static class Trophies
{
    const string Folder = "/app0/user/trophies", Set = "NPWR95720_00", Relay = "/app0/clr/trophy_relay.elf", Game = "Slay the Spire 2";      // the relay sees Folder as /data/homebrew/<title>/user/trophies
    static readonly Achievement[] All = Enum.GetValues<Achievement>().OrderBy(a => (int)a).ToArray(); static readonly object _lock = new(); static bool _made, _busy, _again; static Dictionary<int, long> _have = new(); static int _step = -1; static readonly List<(string, byte[])> _files = new(); static string _stamp;
    public static void Install(Harmony h)
    {
        if (!Ready) { Boot.Say("trophies: this version of the game counts wins in a way the port doesn't know"); return; }
        void P(Type t, string n, string own) => h.Patch(AccessTools.Method(t, n), prefix: new HarmonyMethod(typeof(Trophies), own));
        P(typeof(AchievementsUtil), "Unlock", nameof(Unlock)); P(typeof(AchievementsHelper), "AfterRunEnded", nameof(RunEnded)); P(typeof(AchievementsHelper), "CheckForDefeatedAllEnemiesAchievement", nameof(FightWon)); P(typeof(AchievementsHelper), "AfterBossDefeated", nameof(BossDefeated));
    }
    // Two things have other names from 0.115 on: whether a run counts, and a character's wins (one number before, one for each game mode now)
    static readonly MethodInfo _locked = AccessTools.Method("MegaCrit.Sts2.Core.Helpers.GameModeHelper:AreAchievementsAndEpochsLockedForRun"), _lockedOld = AccessTools.Method("MegaCrit.Sts2.Core.Runs.GameModeExtension:AreAchievementsAndEpochsLocked");
    static bool Counts(Player p) => p == null || !(bool)(_locked != null ? _locked.Invoke(null, new object[] { p.RunState }) : _lockedOld.Invoke(null, new object[] { p.RunState.GameMode }));
    static readonly PropertyInfo _wins = typeof(CharacterStats).GetProperty("TotalWins"); static readonly (PropertyInfo Mode, PropertyInfo Wins)[] _winsByMode = typeof(CharacterStats).GetProperties().Select(m => (m, m.PropertyType.GetProperty("TotalWins"))).Where(m => m.Item2 != null).ToArray();
    static int Wins(CharacterStats c) => _wins != null ? (int)_wins.GetValue(c) : _winsByMode.Sum(m => m.Mode.GetValue(c) is { } s ? (int)m.Wins.GetValue(s) : 0);
    public static bool Ready => (_locked ?? _lockedOld) != null && (_wins != null || _winsByMode.Length > 0);
    static bool Earn(string name) => Enum.TryParse<Achievement>(name, out var a) && Earn(a);
    static bool Earn(Achievement a)
    {
        var s = SaveManager.Instance; if (s.Progress.IsAchievementUnlocked(a)) return false; s.Progress.AddUnlockedAchievement(a, DateTimeOffset.UtcNow.ToUnixTimeSeconds()); Boot.Say("achievement: " + a); return true;
    }
    static void Keep(bool any) { if (!any) return; SaveManager.Instance.SaveProgressFile(); (AccessTools.Field(typeof(AchievementsUtil), "AchievementsChanged")?.GetValue(null) as Action)?.Invoke(); Sync(); }
    static void Try(Action a) { try { a(); } catch (Exception e) { Boot.Say("achievements: " + e); } }
    static bool Unlock(Achievement achievement, Player localPlayer) { Try(() => { if (Counts(localPlayer)) Keep(Earn(achievement)); }); return false; }
    static bool BossDefeated(Player localPlayer) { Try(() => { if (Counts(localPlayer)) Keep(Earn("DefeatOneBoss")); }); return false; }
    static bool FightWon(Player localPlayer) { Try(() => { if (Counts(localPlayer)) Keep(FromSave()); }); return false; }
    static bool RunEnded(Player player, bool isVictory)
    {
        Try(() =>
        {
            if (!Counts(player)) return; bool any = FromSave();
            if (isVictory)
            {
                any |= Earn(Cased(player.Character.Id.Entry) + "Win"); var first = player.Character.StartingRelics.Select(r => r.Id).ToHashSet();
                if (player.Relics.All(r => first.Contains(r.Id))) any |= Earn("NoRelicWin");
                if (player.Deck.Cards.Count > 0 && player.Deck.Cards.All(c => c.IsUpgraded || !c.IsUpgradable)) any |= Earn("AllCardsUpgraded");
            }
            Keep(any);
        }); return false;
    }
    static string Cased(string id) => string.Concat(id.Split('_').Select(w => w.Length == 0 ? w : char.ToUpperInvariant(w[0]) + w[1..].ToLowerInvariant()));
    // what the save's own numbers show, so that what was done before (or on the PC) counts too
    static bool FromSave()
    {
        var p = SaveManager.Instance.Progress; bool any = false; int wins = 0;
        foreach (var c in p.CharacterStats) if (Wins(c.Value) > 0) { wins++; any |= Earn(Cased(c.Key.Entry) + "Win"); }
        bool Won(MonsterModel m) => p.EnemyStats.TryGetValue(m.Id, out var e) && e.TotalWins > 0;
        foreach (var a in ModelDb.Acts) if (Enum.TryParse<Achievement>("Defeat" + Cased(a.Id.Entry) + "Enemies", out var done) && !p.IsAchievementUnlocked(done) && a.AllMonsters.Any() && a.AllMonsters.All(Won)) any |= Earn(done);
        if (wins > 0 || ModelDb.Acts.Any(a => a.AllBossEncounters.Any(b => p.EncounterStats.TryGetValue(b.Id, out var e) && e.TotalWins > 0))) any |= Earn("DefeatOneBoss");
        if (p.FloorsClimbed >= 10000) any |= Earn("FloorTenThousand"); return any;
    }
    public static void Menu(Node any)
    {
        Try(() =>
        {
            if (FromSave()) { SaveManager.Instance.SaveProgressFile(); (AccessTools.Field(typeof(AchievementsUtil), "AchievementsChanged")?.GetValue(null) as Action)?.Invoke(); }
            if (_step >= 0) { Sync(); return; } if (System.Environment.GetEnvironmentVariable("PS5_TEST_PROFILE") != null && System.Environment.GetEnvironmentVariable("PORT_TROPHIES") == null) return;
            if (!File.Exists(Relay)) { Boot.Say("trophies: the relay isn't there"); return; }
            Directory.CreateDirectory(Folder); _step = 0; _stamp = "1 " + Set + " " + string.Join("|", All.Select(a => Text(a, "title") + "/" + Text(a, "description"))) + Text(null, "title");
            if (File.Exists(Folder + "/TROPHY.UCP") && File.Exists(Folder + "/made.txt") && File.ReadAllText(Folder + "/made.txt") == _stamp) { _made = true; _step = All.Length + 1; Sync(); return; }
            ((SceneTree)Engine.GetMainLoop()).ProcessFrame += Frame;
        });
    }
    static string Text(Achievement? a, string part) { try { return new LocString("achievements", (a == null ? "ALL_OTHER_ACHIEVEMENTS" : MegaCrit.Sts2.Core.Helpers.StringHelper.SnakeCase(a.ToString()).ToUpperInvariant()) + "." + part).GetRawText(); } catch { return a?.ToString() ?? "All other achievements"; } }
    // one picture a frame; making a PNG of it happens beside the game
    static readonly List<Task<(string, byte[])>> _work = new();
    static void Frame()
    {
        try
        {
            if (_step <= All.Length)
            {
                int n = _step++; Image i = n == 0 ? Image.LoadFromFile("/app0/sce_sys/icon0.png") : ResourceLoader.Load<Texture2D>(NAchievementHolder.GetPathForAchievement(All[n - 1])).GetImage();
                _work.Add(Task.Run(() => ($"trop{n:0000}.png", Png(i)))); return;
            }
            if (_work.Any(t => !t.IsCompleted)) return; ((SceneTree)Engine.GetMainLoop()).ProcessFrame -= Frame; var f = _work.Select(t => t.Result).ToList(); _work.Clear(); f.Insert(0, ("icon0_en-US.png", f[0].Item2));
            Task.Run(() => { try { Make(f); lock (_lock) _made = true; Boot.Say("trophies: set made, " + new FileInfo(Folder + "/TROPHY.UCP").Length + " bytes"); Callable.From(Sync).CallDeferred(); } catch (Exception e) { Boot.Say("trophies: " + e); } });
        }
        catch (Exception e) { ((SceneTree)Engine.GetMainLoop()).ProcessFrame -= Frame; Boot.Say("trophies: " + e); }
    }
    static byte[] Png(Image i)
    {
        if (i.IsCompressed()) i.Decompress(); i.ClearMipmaps(); i.Convert(Image.Format.Rgba8); int w = i.GetWidth(), h = i.GetHeight(), m = Math.Max(w, h); i.Resize(512 * w / m, 512 * h / m, Image.Interpolation.Lanczos);
        var o = Image.CreateEmpty(512, 512, false, Image.Format.Rgba8); o.Fill(new Color(0.07f, 0.07f, 0.12f)); o.BlendRect(i, new Rect2I(0, 0, i.GetWidth(), i.GetHeight()), new Vector2I((512 - i.GetWidth()) / 2, (512 - i.GetHeight()) / 2)); o.Convert(Image.Format.Rgb8); return o.SavePngToBuffer();
    }
    static int Grade(Achievement a) => a.ToString() switch { "FloorTenThousand" or "NoRelicWin" or "AllCardsUpgraded" => 2, var s when s.EndsWith("Win") || s.EndsWith("Enemies") => 3, _ => 4 };      // 2 gold, 3 silver, 4 bronze; number 0, all of them: platinum
    static string Js(string s) { var b = new StringBuilder("\""); foreach (char c in s) { if (c is '"' or '\\') b.Append('\\'); b.Append(c < 32 ? ' ' : c); } return b.Append('"').ToString(); }
    static string Plain(string s) => System.Text.RegularExpressions.Regex.Replace(s, @"\[/?[a-z_0-9= #]+\]", "");
    static void Make(List<(string, byte[])> files)
    {
        var conf = new StringBuilder($"{{\"schemaVersion\":\"1.00\",\"trophyDefinitionRevision\":1,\"platform\":[\"PS5\"],\"trophyNpCommId\":\"{Set}\",\"udsNpCommId\":\"{Set}\",\"trophySetVersion\":\"01.00\",\"defaultLanguage\":\"en-US\",\"languages\":[\"en-US\"],\"trophies\":[{{\"id\":\"0000\",\"hidden\":false,\"grade\":\"P\",\"hasReward\":false}}");
        var meta = new StringBuilder($"{{\"schemaVersion\":\"0.90\",\"trophyDefinitionRevision\":1,\"trophySetVersion\":\"01.00\",\"trophyNpCommId\":\"{Set}\",\"metadata\":{{\"titleMetadata\":{{\"name\":{Js(Game)}}},\"trophyMetadata\":[{{\"id\":\"0000\",\"name\":{Js(Plain(Text(null, "title")))},\"detail\":{Js(Plain(Text(null, "description")))}}}"); var list = new StringBuilder("0 1 0 -1\n");
        for (int n = 1; n <= All.Length; n++)
        {
            var a = All[n - 1]; int g = Grade(a);
            conf.Append($",{{\"id\":\"{n:0000}\",\"hidden\":false,\"grade\":\"{"?PGSB"[g]}\",\"hasReward\":false,\"platinumTrophyId\":\"0000\",\"unlockCondition\":{{\"udsStatId\":\"{n}\",\"comparator\":\"ge\",\"targetValue\":\"1\",\"progressive\":false,\"locations\":[{{\"unlockType\":\"client\",\"platform\":[\"PS5\"]}}]}}}}");
            meta.Append($",{{\"id\":\"{n:0000}\",\"name\":{Js(Plain(Text(a, "title")))},\"detail\":{Js(Plain(Text(a, "description")))}}}"); list.Append($"{n} {g} 0 0\n");
        }
        files.Add(("tropconf.json", Encoding.UTF8.GetBytes(conf + "]}"))); files.Add(("tropmeta_en-US.json", Encoding.UTF8.GetBytes(meta + "]}}")));
        // header (0x60 bytes: mark, version, size, files, 64, SHA-1), a 64 byte line for each file, the files, each followed by 1 to 16 zeros
        int at = (0x60 + files.Count * 64 + 15) & ~15; var o = new byte[at + files.Sum(f => f.Item2.Length + 16 - f.Item2.Length % 16)]; void Put(int p, long v, int n) { while (n-- > 0) { o[p + n] = (byte)v; v >>= 8; } }
        Put(0, 0xB228C60A, 4); Put(4, 1, 4); Put(8, o.Length, 8); Put(16, files.Count, 4); Put(20, 64, 4);
        for (int i = 0; i < files.Count; i++) { int e = 0x60 + i * 64; Encoding.ASCII.GetBytes(files[i].Item1).CopyTo(o, e); Put(e + 32, at, 8); Put(e + 40, files[i].Item2.Length, 8); files[i].Item2.CopyTo(o, at); at += files[i].Item2.Length + 16 - files[i].Item2.Length % 16; }
        Sha1(o).CopyTo(o, 0x1C); File.WriteAllBytes(Folder + "/TROPHY.UCP", o); File.WriteAllText(Folder + "/trophies.txt", list.ToString()); File.WriteAllText(Folder + "/name.txt", Game + "\n"); File.WriteAllText(Folder + "/made.txt", _stamp);
    }
    static byte[] Sha1(byte[] d)
    {
        uint a0 = 0x67452301, b0 = 0xEFCDAB89, c0 = 0x98BADCFE, d0 = 0x10325476, e0 = 0xC3D2E1F0; var m = new byte[(d.Length + 72) / 64 * 64]; d.CopyTo(m, 0); m[d.Length] = 0x80; for (int i = 0; i < 8; i++) m[^(i + 1)] = (byte)((long)d.Length * 8 >> i * 8); var w = new uint[80]; static uint R(uint x, int n) => x << n | x >> 32 - n;
        for (int p = 0; p < m.Length; p += 64)
        {
            for (int i = 0; i < 80; i++) w[i] = i < 16 ? (uint)(m[p + i * 4] << 24 | m[p + i * 4 + 1] << 16 | m[p + i * 4 + 2] << 8 | m[p + i * 4 + 3]) : R(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1); uint a = a0, b = b0, c = c0, e4 = d0, e = e0;
            for (int i = 0; i < 80; i++) { uint f = i < 20 ? b & c | ~b & e4 : i < 40 || i >= 60 ? b ^ c ^ e4 : b & c | b & e4 | c & e4, k = i < 20 ? 0x5A827999 : i < 40 ? 0x6ED9EBA1 : i < 60 ? 0x8F1BBCDC : 0xCA62C1D6, t = R(a, 5) + f + e + k + w[i]; e = e4; e4 = c; c = R(b, 30); b = a; a = t; }
            a0 += a; b0 += b; c0 += c; d0 += e4; e0 += e;
        }
        var r = new byte[20]; uint[] h = { a0, b0, c0, d0, e0 }; for (int i = 0; i < 20; i++) r[i] = (byte)(h[i / 4] >> 24 - i % 4 * 8); return r;
    }
    // ---- brings the console's list up to date, one order at a time beside the game
    static void Sync()
    {
        var u = SaveManager.Instance.Progress.UnlockedAchievements; var h = new Dictionary<int, long>(); for (int n = 1; n <= All.Length; n++) if (u.TryGetValue(All[n - 1], out var t)) h[n] = t; if (h.Count == All.Length) h[0] = h.Values.Max();
        lock (_lock) { _have = h; if (!_made) return; if (_busy) { _again = true; return; } _busy = true; }
        Task.Run(() => { for (;;) { Dictionary<int, long> now; lock (_lock) { now = _have; _again = false; } try { Order(now); } catch (Exception e) { Boot.Say("trophies: " + e.GetType().Name + ": " + e.Message); } lock (_lock) if (!_again) { _busy = false; return; } } });
    }
    static void Order(Dictionary<int, long> have)
    {
        if (System.Environment.GetEnvironmentVariable("PORT_TROPHIES") == "make") { Boot.Say("trophies: set only, nothing sent; earned: " + string.Join(" ", have.Keys)); return; }
        var known = Folder + "/shown.txt"; var old = File.Exists(known) ? File.ReadAllLines(known).Select(int.Parse).ToHashSet() : new HashSet<int>(); var show = have.Keys.Where(n => !old.Contains(n)).OrderBy(n => n == 0 ? 999 : n).ToList(); var user = System.Environment.GetEnvironmentVariable("PS5_USER");
        if (show.Count == 0 && File.Exists(known)) return; if (string.IsNullOrEmpty(user)) { Boot.Say("trophies: no user"); return; }
        File.WriteAllText(Folder + "/unlocked.txt", string.Concat(have.Select(x => $"{x.Key} {x.Value}\n"))); File.WriteAllText(Folder + "/toast.txt", string.Concat(show.TakeLast(8).Select(n => $"{n} {Plain(Text(n == 0 ? null : All[n - 1], "title"))}\n")));
        var id = DateTime.UtcNow.Ticks.ToString(); File.Delete(Folder + "/result.txt"); File.WriteAllText(Folder + "/job.txt", $"{id} {Set} {user}\n");
        using (var s = new Socket(AddressFamily.InterNetwork, SocketType.Stream, ProtocolType.Tcp)) { s.Connect(new IPEndPoint(IPAddress.Loopback, 9021)); var b = File.ReadAllBytes(Relay); for (int k = 0; k < b.Length;) k += s.Send(b, k, b.Length - k, SocketFlags.None); s.Shutdown(SocketShutdown.Send); }
        for (int i = 0; i < 200; i++)
        {
            Thread.Sleep(250); if (!File.Exists(Folder + "/result.txt")) continue; var r = File.ReadAllText(Folder + "/result.txt").Trim(); if (!r.StartsWith(id)) continue; Boot.Say("trophies: " + r[(id.Length + 1)..]);
            if (r.Contains(" OK ")) File.WriteAllLines(known, old.Concat(show).Select(n => n.ToString())); return;
        }
        Boot.Say("trophies: no answer");
    }
}
