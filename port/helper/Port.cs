// The port's own part inside .NET: keeps work that would make a frame late off the main thread. Loaded by the app, not a mod.
using System; using System.Collections.Generic; using System.Diagnostics; using System.IO; using System.Linq; using System.Reflection; using System.Runtime.CompilerServices; using System.Runtime.InteropServices; using System.Threading; using System.Threading.Tasks;
using HarmonyLib; using MegaCrit.Sts2.Core.Saves; using MegaCrit.Sts2.Core.Nodes.Screens.MainMenu;

namespace Sts2Port;
public static class Boot
{
    public static bool Off(string n) => Environment.GetEnvironmentVariable("PORT_NO_" + n) != null;
    public static void Say(string s) => Console.WriteLine("[port] " + s);
    [UnmanagedCallersOnly] public static int Start()
    {
        try
        {
            var h = new Harmony("sts2port");
            if (!Off("SAVES")) Saves.Install(h);
            if (!Off("TROPHIES")) { Trophies.Install(h); h.Patch(AccessTools.Method(typeof(NMainMenu), "_Ready"), postfix: new HarmonyMethod(typeof(Boot), nameof(Menu))); }
            if (!Off("GC")) h.Patch(typeof(GC).GetMethod("Collect", Type.EmptyTypes), prefix: new HarmonyMethod(typeof(Boot), nameof(Collect)));
            if (!Off("WARM")) h.Patch(AccessTools.Method(typeof(NMainMenu), "_Ready"), postfix: new HarmonyMethod(typeof(Warm), nameof(Warm.Go)));
            if (!Off("WARM") && !Off("EARLY")) Warm.Early();
            if (Environment.GetEnvironmentVariable("PORT_FSBENCH") != null) FsBench();
            Say("ready"); return 0;
        }
        catch (Exception e) { Say("not installed: " + e); return 1; }
    }
    static void Menu(NMainMenu __instance) => Trophies.Menu(__instance);
    // The game cleans up after each room and stands still meanwhile; this way most of it happens beside the game.
    static bool Collect() { GC.Collect(2, GCCollectionMode.Forced, false); return false; }
    static void FsBench()
    {
        try { Say("download0: " + (File.Exists("/download0/persist.txt") ? File.ReadAllText("/download0/persist.txt") : "nothing kept")); File.WriteAllText("/download0/persist.txt", DateTime.Now.ToString()); long n = 0; try { using var f = new FileStream("/download0/fill", FileMode.Create); var mb = new byte[1 << 20]; for (; n < 600; n++) f.Write(mb); } catch (Exception e) { Say(e.Message); } File.Delete("/download0/fill"); Say($"download0 holds {n} MB or more; usb0: " + string.Join(" ", Directory.GetFileSystemEntries("/mnt"))); } catch (Exception e) { Say("" + e); }
        foreach (var d in new[] { "/app0/user", "/download0", "/temp0", "/data/sts2port", "/mnt/usb0" })
        {
            try
            {
                var p = d + "/fsbench"; string r = ""; var w = new Stopwatch(); var data = new byte[50000];
                void T(string n, Action a) { w.Restart(); a(); r += $" {n} {w.Elapsed.TotalMilliseconds:0.0}"; }
                for (int i = 0; i < 3; i++)
                {
                    T("mkdir", () => Directory.CreateDirectory(p)); FileStream f = null; T("create", () => f = new FileStream(p + "/a.tmp", FileMode.Create)); T("write", () => f.Write(data)); T("close", () => f.Dispose());
                    T("overwrite", () => File.WriteAllBytes(p + "/a.tmp", data)); T("sync", () => { using var g = new FileStream(p + "/a.tmp", FileMode.Open, FileAccess.Write); g.Flush(true); }); T("rename", () => File.Move(p + "/a.tmp", p + "/a", true)); T("exists", () => File.Exists(p + "/a")); T("append", () => File.AppendAllText(p + "/a", "x")); T("read", () => File.ReadAllBytes(p + "/a")); T("delete", () => File.Delete(p + "/a")); T("rmdir", () => Directory.Delete(p)); r += " |";
                }
                Say("files in " + d + ":" + r);
            }
            catch (Exception e) { Say("files in " + d + ": " + e.Message); }
        }
    }
}

// Saving: the content is taken at once, one thread writes it in the same order. Whoever asks for such a file meanwhile gets the new content.
static class Saves
{
    sealed class Job { public GodotFileIo Io; public string Path; public byte[] Bytes; }
    static readonly LinkedList<Job> _jobs = new(); static readonly object _lock = new(); static Job _now; [ThreadStatic] static bool _writer; static int _written, _merged;
    public static void Install(Harmony h)
    {
        var t = typeof(GodotFileIo); HarmonyMethod M(string n) => new(typeof(Saves), n);
        h.Patch(AccessTools.Method(t, "WriteFile", new[] { typeof(string), typeof(byte[]) }), prefix: M(nameof(Write))); h.Patch(AccessTools.Method(t, "WriteFileAsync", new[] { typeof(string), typeof(byte[]) }), prefix: M(nameof(WriteAsync)));
        h.Patch(AccessTools.Method(t, "ReadFile"), prefix: M(nameof(Read))); h.Patch(AccessTools.Method(t, "ReadFileAsync"), prefix: M(nameof(ReadAsync))); h.Patch(AccessTools.Method(t, "FileExists"), prefix: M(nameof(Exists)));
        foreach (var n in new[] { "GetLastModifiedTime", "GetFileSize", "SetLastModifiedTime", "DeleteFile", "RenameFile", "GetFilesInDirectory", "GetDirectoriesInDirectory", "DeleteDirectory", "DeleteTemporaryFiles" }) if (AccessTools.Method(t, n) is { } m) h.Patch(m, prefix: M(nameof(Wait)));
        AppDomain.CurrentDomain.ProcessExit += (_, _) => WaitAll(); new Thread(Loop) { IsBackground = true, Name = "saves" }.Start();
    }
    static void Loop()
    {
        _writer = true;
        while (true)
        {
            lock (_lock) { _now = null; Monitor.PulseAll(_lock); while (_jobs.Count == 0) Monitor.Wait(_lock); _now = _jobs.First.Value; _jobs.RemoveFirst(); }
            try { _now.Io.WriteFile(_now.Path, _now.Bytes); _written++; } catch (Exception e) { Boot.Say("could not save " + _now.Path + ": " + e); }
        }
    }
    static void Add(GodotFileIo io, string path, byte[] b)
    {
        path = io.GetFullPath(path);
        lock (_lock)
        {
            for (var n = _jobs.First; n != null; n = n.Next) if (n.Value.Path == path) { _jobs.Remove(n); _merged++; break; }      // an older version nobody needs any more
            _jobs.AddLast(new Job { Io = io, Path = path, Bytes = b }); Monitor.PulseAll(_lock);
        }
    }
    static byte[] Pending(string path) { lock (_lock) { for (var n = _jobs.Last; n != null; n = n.Previous) if (n.Value.Path == path) return n.Value.Bytes; return _now != null && _now.Path == path ? _now.Bytes : null; } }
    public static void WaitAll() { if (_writer) return; lock (_lock) { if (_jobs.Count == 0 && _now == null) return; var w = Stopwatch.StartNew(); while ((_jobs.Count > 0 || _now != null) && w.ElapsedMilliseconds < 10000) Monitor.Wait(_lock, 1000); Boot.Say($"waited {w.ElapsedMilliseconds} ms for saving"); } }
    static bool Write(GodotFileIo __instance, string path, byte[] bytes) { if (_writer) return true; Add(__instance, path, bytes); return false; }
    static bool WriteAsync(GodotFileIo __instance, string path, byte[] bytes, ref Task __result) { if (_writer) return true; Add(__instance, path, bytes); __result = Task.CompletedTask; return false; }
    static bool Read(GodotFileIo __instance, string path, ref string __result) { if (_writer || Pending(__instance.GetFullPath(path)) is not { } b) return true; __result = System.Text.Encoding.UTF8.GetString(b); return false; }
    static bool ReadAsync(GodotFileIo __instance, string path, ref Task<string> __result) { if (_writer || Pending(__instance.GetFullPath(path)) is not { } b) return true; __result = Task.FromResult(System.Text.Encoding.UTF8.GetString(b)); return false; }
    static bool Exists(GodotFileIo __instance, string path, ref bool __result) { if (_writer || Pending(__instance.GetFullPath(path)) == null) return true; __result = true; return false; }
    static void Wait() => WaitAll();
}

// Compiles the game's and the mods' code in the background from the main menu on, so that nothing has to be compiled the first time it is used.
// It starts with every method there is and follows the calls in them to generic code made for the game's own types (async methods, collections).
static class Warm
{
    const BindingFlags All = BindingFlags.DeclaredOnly | BindingFlags.Instance | BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic;
    static readonly bool _stats = Environment.GetEnvironmentVariable("PORT_WARM_STATS") != null; static readonly System.Collections.Concurrent.ConcurrentBag<string> _stat = new();
    static int _started, _done, _failed, _open; static readonly System.Collections.Concurrent.ConcurrentQueue<MethodBase>[] _work = { new(), new(), new() }; [ThreadStatic] static int _rank; static readonly System.Collections.Concurrent.ConcurrentDictionary<(IntPtr, IntPtr), byte> _seen = new(); static readonly System.Collections.Concurrent.ConcurrentDictionary<Type, byte> _types = new(); static readonly System.Collections.Concurrent.ConcurrentDictionary<Assembly, byte> _own = new();
    static readonly System.Reflection.Emit.OpCode[] _one = new System.Reflection.Emit.OpCode[256], _two = new System.Reflection.Emit.OpCode[256];
    // From the start: the game's own code, while the main thread is still loading. From the main menu on: the mods' code, then the engine's.
    public static void Early() => Begin(false);
    public static void Go(NMainMenu __instance) { if (!Boot.Off("EFFECTS")) try { Effects.Go(__instance); } catch (Exception e) { Boot.Say("effects: " + e); } if (Interlocked.Exchange(ref _started, 1) == 0) Begin(true); }
    static void Begin(bool rest) => new Thread(() => { try { Run(rest); } catch (Exception e) { Boot.Say("compile ahead: " + e); } }) { IsBackground = true, Name = "warm", Priority = ThreadPriority.BelowNormal }.Start();
    static readonly object _one_at_a_time = new();
    static void Run(bool rest)
    {
        lock (_one_at_a_time)
        {
            foreach (var f in typeof(System.Reflection.Emit.OpCodes).GetFields(BindingFlags.Public | BindingFlags.Static)) { var o = (System.Reflection.Emit.OpCode)f.GetValue(null); if (o.Size == 1) _one[o.Value & 255] = o; else _two[o.Value & 255] = o; }
            var w = Stopwatch.StartNew(); var skip = new HashSet<string> { "Sts2Port", "PerfProbe", "Steamworks.NET", "SharpGen.Runtime", "SharpGen.Runtime.COM", "Vortice.DXGI", "Vortice.DirectX", "Vortice.Mathematics", "Sentry", "Sentry.Godot" };
            var core = Path.GetDirectoryName(typeof(object).Assembly.Location) is { Length: > 0 } l ? l : "/app0/clr/shared"; var game = typeof(NMainMenu).Assembly;
            var list = !rest ? new List<Assembly> { game } : AppDomain.CurrentDomain.GetAssemblies().Where(a => a != game && !a.IsDynamic && !skip.Contains(a.GetName().Name) && !a.Location.StartsWith(core)).ToList(); foreach (var a in list) _own.TryAdd(a, 0);
            int before = _done;
            foreach (var a in list)
            {
                Type[] types; try { types = a.GetTypes(); } catch (ReflectionTypeLoadException e) { types = e.Types.Where(t => t != null).ToArray(); }
                _rank = a == game ? 0 : a.GetName().Name == "GodotSharp" ? 2 : 1; foreach (var t in types) if (!t.ContainsGenericParameters) AddType(t);
            }
            long found = w.ElapsedMilliseconds; int first = _open, n = int.TryParse(Environment.GetEnvironmentVariable("PORT_WARM_THREADS"), out var x) ? x : 6; var ts = new Thread[n];
            for (int i = 0; i < n; i++) { ts[i] = new Thread(Work) { IsBackground = true, Priority = ThreadPriority.BelowNormal, Name = "warm" + i }; ts[i].Start(); }
            foreach (var t in ts) t.Join(); Boot.Say($"compiled ahead ({(rest ? "mods, engine" : "game")}): {_done - before} methods ({first} listed in {found} ms), {_failed} not possible, done after {w.ElapsedMilliseconds} ms");
            if (_stats) { foreach (var g in _stat.GroupBy(k => k).OrderByDescending(g => g.Count()).Take(40)) Boot.Say("warm " + g.Count() + " " + g.Key); } if (rest) { _seen.Clear(); _types.Clear(); }
        }
    }
    static bool Useless(MethodBase m) { var t = m.DeclaringType; if (t == null) return false; var n = t.Name; return t == typeof(Unsafe) || n.StartsWith("DebugFinalizableAsync") || n.StartsWith("<>z__") || n == "<PrivateImplementationDetails>" || (n == "VariantUtils" && m.Name.Contains("UnsafeAs")); }
    static void AddType(Type t) { try { foreach (var m in t.GetMethods(All)) Add(m); foreach (var c in t.GetConstructors(All)) if (!c.IsStatic) Add(c); } catch { } }
    static void Add(MethodBase m)
    {
        if (m.IsAbstract || m.ContainsGenericParameters || (m.GetMethodImplementationFlags() & (MethodImplAttributes.InternalCall | MethodImplAttributes.Runtime)) != 0 || (m.Attributes & MethodAttributes.PinvokeImpl) != 0 || Useless(m)) return;
        if (_seen.TryAdd((m.MethodHandle.Value, m.DeclaringType == null ? 0 : m.DeclaringType.TypeHandle.Value), 0)) { if (_stats && (m.IsGenericMethod || m.DeclaringType is { IsGenericType: true })) _stat.Add((m.DeclaringType is { IsGenericType: true } d ? d.GetGenericTypeDefinition().FullName : m.DeclaringType + "::" + m.Name)); Interlocked.Increment(ref _open); _work[_rank].Enqueue(m); }
    }
    static bool Value(Type t) => t.IsValueType || (t.IsGenericType && t.GetGenericArguments().Any(Value)) || (t.HasElementType && Value(t.GetElementType()));
    // Worth compiling: generic code for a value type gets its own version; other generic code only counts when it isn't .NET's, whose shared version is compiled already.
    static bool Special(Type[] args, Assembly a) => args.Length > 0 && (_own.ContainsKey(a) || args.Any(Value));
    static void Work()
    {
        while (Volatile.Read(ref _open) > 0)
        {
            MethodBase m = null; for (_rank = 0; _rank < 3 && !_work[_rank].TryDequeue(out m); _rank++) ; if (m == null) { Thread.Sleep(1); continue; }
            try { Follow(m); } catch { }
            try
            {
                var ta = m.DeclaringType is { IsGenericType: true } d ? d.GetGenericArguments() : Type.EmptyTypes; var ma = m.IsGenericMethod ? m.GetGenericArguments() : Type.EmptyTypes;
                if (ta.Length + ma.Length == 0) RuntimeHelpers.PrepareMethod(m.MethodHandle); else RuntimeHelpers.PrepareMethod(m.MethodHandle, ta.Concat(ma).Select(t => t.TypeHandle).ToArray());
                Interlocked.Increment(ref _done);
            }
            catch { Interlocked.Increment(ref _failed); }
            Interlocked.Decrement(ref _open);
        }
    }
    static void Follow(MethodBase m)
    {
        var il = m.GetMethodBody()?.GetILAsByteArray(); if (il == null) return; var ta = m.DeclaringType is { IsGenericType: true } d ? d.GetGenericArguments() : null; var ma = m.IsGenericMethod ? m.GetGenericArguments() : null;
        for (int i = 0; i < il.Length;)
        {
            var o = il[i] == 0xFE ? _two[il[i + 1]] : _one[il[i]]; i += o.Size == 2 ? 2 : 1;
            switch (o.OperandType)
            {
                case System.Reflection.Emit.OperandType.InlineNone: break;
                case System.Reflection.Emit.OperandType.ShortInlineBrTarget: case System.Reflection.Emit.OperandType.ShortInlineI: case System.Reflection.Emit.OperandType.ShortInlineVar: i++; break;
                case System.Reflection.Emit.OperandType.InlineVar: i += 2; break;
                case System.Reflection.Emit.OperandType.InlineI8: case System.Reflection.Emit.OperandType.InlineR: i += 8; break;
                case System.Reflection.Emit.OperandType.InlineSwitch: i += 4 + 4 * BitConverter.ToInt32(il, i); break;
                case System.Reflection.Emit.OperandType.InlineMethod:
                    int token = BitConverter.ToInt32(il, i); i += 4; int kind = token >> 24; if (kind != 0x0A && kind != 0x2B && (ta == null && ma == null)) break;       // a plain method of the same module is in the list already
                    try
                    {
                        var c = m.Module.ResolveMethod(token, ta, ma); var t = c.DeclaringType; if (t == null || t.ContainsGenericParameters || typeof(Delegate).IsAssignableFrom(t)) break;
                        bool type = t.IsGenericType && Special(t.GetGenericArguments(), t.Assembly);
                        if (type || (c.IsGenericMethod && Special(c.GetGenericArguments(), t.Assembly))) Add(c);
                        if (type && !t.IsInterface && (o.Value == System.Reflection.Emit.OpCodes.Newobj.Value || c.IsStatic) && _types.TryAdd(t, 0))       // made here: also what can be called through a base class or an interface
                            foreach (var v in t.GetMethods(All)) if (v.IsVirtual) Add(v);
                    }
                    catch { }
                    break;
                default: i += 4; break;
            }
        }
    }
}
