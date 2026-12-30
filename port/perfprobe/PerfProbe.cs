// Test only: says for every slow frame where its time went, and can start the game's own auto-player (AUTOSLAY=<seed> in args.txt).
using System; using System.Diagnostics; using System.Runtime; using HarmonyLib; using Godot;
using System.Collections.Concurrent; using System.Diagnostics.Tracing; using MegaCrit.Sts2.Core.AutoSlay; using MegaCrit.Sts2.Core.Modding; using MegaCrit.Sts2.Core.Nodes.Screens.MainMenu;

// Names what is compiled on the main thread (PROBE_JIT=1).
sealed class JitNames : EventListener
{
    public static readonly ConcurrentQueue<string> Names = new(); public static int Main;
    protected override void OnEventSourceCreated(EventSource s) { if (s.Name == "Microsoft-Windows-DotNETRuntime") EnableEvents(s, EventLevel.Verbose, (EventKeywords)0x10); }
    protected override void OnEventWritten(EventWrittenEventArgs e) { if (e.EventName != null && e.EventName.StartsWith("MethodLoadVerbose") && e.OSThreadId == Main && e.Payload.Count > 8) Names.Enqueue(e.Payload[6] + "::" + e.Payload[7] + " f" + e.Payload[5]); }
}

[ModInitializer("Init")]
public static class PerfProbe
{
    static JitNames _names;
    static bool _started; static long _last; static TimeSpan _gc, _jit; static long _methods, _pipes, _bytes; static int _g2, _frames; static int[] _hist = new int[6]; static double _sinceMs;
    public static void Init()
    {
        new Harmony("perfprobe").Patch(AccessTools.Method(typeof(NMainMenu), "_Ready"), postfix: new HarmonyMethod(typeof(PerfProbe), nameof(MenuReady)));
        if (System.Environment.GetEnvironmentVariable("PROBE_JIT") != null) { JitNames.Main = OsThread(); _names = new JitNames(); }
        ((SceneTree)Engine.GetMainLoop()).ProcessFrame += Frame;
    }
    static int OsThread() { var p = AccessTools.Property(typeof(System.Threading.Thread), "CurrentOSThreadId"); return p == null ? 0 : (int)Convert.ToInt64(p.GetValue(null)); }
    static long Pipes() { long n = 0; for (var i = RenderingServer.RenderingInfo.PipelineCompilationsCanvas; i <= RenderingServer.RenderingInfo.PipelineCompilationsSpecialization; i++) n += (long)RenderingServer.GetRenderingInfo(i); return n; }
    static void Frame()
    {
        long now = Stopwatch.GetTimestamp(); double ms = _last == 0 ? 0 : (now - _last) * 1000.0 / Stopwatch.Frequency; _last = now;
        var gc = GC.GetTotalPauseDuration(); var jit = JitInfo.GetCompilationTime(true); long m = JitInfo.GetCompiledMethodCount(true), p = Pipes(), b = GC.GetAllocatedBytesForCurrentThread(); int g2 = GC.CollectionCount(2);
        int h = ms < 18.5 ? 0 : ms < 25 ? 1 : ms < 35 ? 2 : ms < 60 ? 3 : ms < 150 ? 4 : 5; _hist[h]++; _frames++; _sinceMs += ms;
        if (ms > 25) Console.WriteLine($"[slow] {ms:0} ms: gc {(gc - _gc).TotalMilliseconds:0} (full {g2 - _g2}), jit {(jit - _jit).TotalMilliseconds:0} ({m - _methods} methods), pipelines {p - _pipes}, allocated {(b - _bytes) >> 10} KB");
        if (_names != null) { var sb = new System.Text.StringBuilder(); int c = 0; while (JitNames.Names.TryDequeue(out var n)) if (c++ < 60) sb.Append(n).Append(" | "); if (ms > 25 && c > 0) Console.WriteLine($"[jit] {c}: {sb}"); }
        if (_sinceMs > 20000) { Console.WriteLine($"[frames] {_frames}: under 18.5 ms {_hist[0]}, 25 ms {_hist[1]}, 35 ms {_hist[2]}, 60 ms {_hist[3]}, 150 ms {_hist[4]}, more {_hist[5]}"); _hist = new int[6]; _frames = 0; _sinceMs = 0; }
        _gc = GC.GetTotalPauseDuration(); _jit = JitInfo.GetCompilationTime(true); _methods = JitInfo.GetCompiledMethodCount(true); _pipes = p; _g2 = g2; _bytes = GC.GetAllocatedBytesForCurrentThread();
    }
    static void MenuReady(NMainMenu __instance)
    {
        var seed = System.Environment.GetEnvironmentVariable("AUTOSLAY"); if (_started || string.IsNullOrEmpty(seed)) return; _started = true;
        __instance.GetTree().CreateTimer(6.0).Timeout += () => { var m = AccessTools.Method(typeof(AutoSlayer), "Start"); var q = m.GetParameters(); var v = new object[q.Length]; v[0] = seed; for (int i = 1; i < v.Length; i++) v[i] = q[i].HasDefaultValue ? q[i].DefaultValue : null; m.Invoke(new AutoSlayer(), v); };   // 0.115 has more parameters than 0.111
    }
}
