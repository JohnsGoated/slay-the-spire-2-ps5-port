// Checks on the console that Harmony can change running code, in the ways Slay the Spire 2 mods do it.
using System.Reflection;
using System.Reflection.Emit;
using System.Runtime.CompilerServices;
using HarmonyLib;

int failed = 0;
void Check(string name, Func<bool> test)
{
    string result;
    try { result = test() ? "PASS" : "FAIL"; } catch (Exception e) { result = "FAIL " + e; }
    if (!result.StartsWith("PASS")) failed++;
    Console.WriteLine($"[harmonytest] {result} {name}");
}
MethodInfo M(string n) => typeof(Target).GetMethod(n, (BindingFlags)60)!;
HarmonyMethod H(string n) => new(typeof(Patches).GetMethod(n, (BindingFlags)60)!);

Console.WriteLine($"[harmonytest] runtime {Environment.Version}, harmony {typeof(Harmony).Assembly.GetName().Version}, ps5={AppContext.GetData("PS5_NATIVE_API") is not null}");
var h = new Harmony("harmonytest");
var t = new Target { Value = 5 };
for (int i = 0; i < 40000; i++) { Target.Add(i, 1); t.Get(); }   // let the runtime recompile these before they are patched
Thread.Sleep(300);
Files.Check();
Check("before patching", () => Target.Add(2, 3) == 5 && t.Get() == 5);
Check("postfix on a hot static method", () => { h.Patch(M("Add"), postfix: H("AddPost")); return Target.Add(2, 3) == 105; });
Check("prefix that skips an instance method", () => { h.Patch(M("Get"), prefix: H("GetPre")); return t.Get() == 77; });
Check("transpiler", () => { h.Patch(M("Seven"), transpiler: H("SevenToNine")); return Target.Seven() == 9; });
Check("finalizer swallows an exception", () => { h.Patch(M("Throws"), finalizer: H("Swallow")); return Target.Throws() == 0; });
Check("ref argument and state", () => { h.Patch(M("Twice"), prefix: H("TwicePre"), postfix: H("TwicePost")); return Target.Twice(4) == 1010; });
Check("struct return", () => { h.Patch(M("Big"), postfix: H("BigPost")); var b = t.Big(3); return b.A == 3 && b.D == 42; });
Check("virtual method", () => { h.Patch(M("Virt"), postfix: H("VirtPost")); Target v = new Derived(); return t.Virt() == "base!" && v.Virt() == "derived+base!"; });
Check("property getter", () => { h.Patch(typeof(Target).GetProperty("Prop")!.GetMethod, postfix: H("PropPost")); return t.Prop == 1001; });
Check("constructor", () => { h.Patch(typeof(Target).GetConstructor(Type.EmptyTypes)!, postfix: H("CtorPost")); return new Target().Value == 33; });
Check("async state machine", () => { h.Patch(AccessTools.AsyncMoveNext(M("Later")), prefix: H("Count")); t.Later().Wait(); return Patches.Counted >= 1; });
Check("framework method", () => { h.Patch(typeof(Version).GetMethod("ToString", Type.EmptyTypes)!, postfix: H("VersionPost")); return new Version(1, 2).ToString() == "1.2 patched"; });
Check("method that calls an init-only setter", () => { h.Patch(M("MakeInit"), prefix: H("Count")); return Target.MakeInit(6).Only == 6; });
Check("unpatch", () => { h.Unpatch(M("Add"), HarmonyPatchType.All, "harmonytest"); return Target.Add(2, 3) == 5; });
Check("reverse call to the original", () => { var o = h.CreateReversePatcher(M("Get"), H("Original")); o.Patch(); return Patches.Original(t) == 5; });
Check("400 patches on generated methods", () =>
{
    var tb = AssemblyBuilder.DefineDynamicAssembly(new("Gen"), AssemblyBuilderAccess.Run).DefineDynamicModule("Gen").DefineType("G", TypeAttributes.Public);
    for (int i = 0; i < 400; i++) { var g = tb.DefineMethod("F" + i, MethodAttributes.Public | MethodAttributes.Static, typeof(int), [typeof(int), typeof(int)]).GetILGenerator(); g.Emit(OpCodes.Ldarg_0); g.Emit(OpCodes.Ldarg_1); g.Emit(OpCodes.Add); g.Emit(OpCodes.Ldc_I4, i); g.Emit(OpCodes.Add); g.Emit(OpCodes.Ret); }
    var type = tb.CreateType(); var sw = System.Diagnostics.Stopwatch.StartNew(); bool ok = true;
    for (int i = 0; i < 400; i++) { var m = type.GetMethod("F" + i)!; h.Patch(m, postfix: H("AddPost")); ok &= (int)m.Invoke(null, [1, 2])! == 103 + i; }
    Console.WriteLine($"[harmonytest]   {sw.ElapsedMilliseconds} ms, {sw.ElapsedMilliseconds / 400.0:F1} ms each"); return ok;
});
Check("still right after garbage collection and more compiling", () =>
{
    for (int i = 0; i < 20; i++) { _ = new byte[8 << 20]; GC.Collect(); }
    Parallel.For(0, 200000, i => { Target.Seven(); t.Get(); }); Thread.Sleep(300);
    return Target.Seven() == 9 && t.Get() == 77 && Target.Twice(4) == 1010;
});
Console.WriteLine($"[harmonytest] {(failed == 0 ? "ALL PASSED" : failed + " FAILED")}");
return failed;

public struct Big { public long A, B, C, D; }
public class Target
{
    public int Value;
    [MethodImpl(MethodImplOptions.NoInlining)] public Target() { }
    [MethodImpl(MethodImplOptions.NoInlining)] public static int Add(int a, int b) => a + b;
    [MethodImpl(MethodImplOptions.NoInlining)] public int Get() => Value;
    public int Only { get; init; }
    [MethodImpl(MethodImplOptions.NoInlining)] public static Target MakeInit(int x) => new Target { Only = x };
    [MethodImpl(MethodImplOptions.NoInlining)] public static int Seven() => 7;
    [MethodImpl(MethodImplOptions.NoInlining)] public static int Throws() => throw new InvalidOperationException("expected");
    [MethodImpl(MethodImplOptions.NoInlining)] public static int Twice(int x) => x * 2;
    [MethodImpl(MethodImplOptions.NoInlining)] public Big Big(long a) => new() { A = a };
    [MethodImpl(MethodImplOptions.NoInlining)] public virtual string Virt() => "base";
    public int Prop { [MethodImpl(MethodImplOptions.NoInlining)] get => 1; }
    public async Task Later() { await Task.Delay(10); Value += 0; }
}
public class Derived : Target { public override string Virt() => "derived+" + base.Virt(); }
public static class Patches
{
    public static int Counted;
    static void AddPost(ref int __result) => __result += 100;
    static bool GetPre(ref int __result) { __result = 77; return false; }
    static IEnumerable<CodeInstruction> SevenToNine(IEnumerable<CodeInstruction> code) { foreach (var c in code) yield return c.opcode == OpCodes.Ldc_I4_7 ? new CodeInstruction(OpCodes.Ldc_I4, 9) : c; }
    static Exception? Swallow(Exception __exception) => null;
    static void TwicePre(ref int x, out int __state) { x += 1; __state = 1000; }
    static void TwicePost(ref int __result, int __state) => __result += __state;
    static void BigPost(ref Big __result) => __result.D = 42;
    static void VirtPost(ref string __result) => __result += "!";
    static void PropPost(ref int __result) => __result += 1000;
    static void CtorPost(Target __instance) => __instance.Value = 33;
    static void Count() => Counted++;
    static void VersionPost(ref string __result) => __result += " patched";
    [MethodImpl(MethodImplOptions.NoInlining)] public static int Original(Target instance) => throw new NotImplementedException();
}

public static class Files
{
public static void Check()
{
    var d = Path.Combine(AppContext.BaseDirectory, "filetest"); Directory.CreateDirectory(d); var a = Path.Combine(d, "a.cfg.new"); var b = Path.Combine(d, "a.cfg");
    void Say(string s) => Console.WriteLine("[harmonytest] files: " + s);
    void Try(string n, Func<object> f) { try { Say(n + ": " + f()); } catch (Exception e) { Say(n + ": " + e.GetType().Name + " " + e.Message); } }
    Try("WriteAllText", () => { File.WriteAllText(b, "x"); return File.Exists(b); });
    Try("Create", () => { using (var f = File.Create(a)) f.WriteByte(65); return File.Exists(a); });
    Try("list", () => string.Join(",", Directory.GetFiles(d).Select(Path.GetFileName)));
    Try("FileInfo", () => new FileInfo(a).Length);
    Try("Move over", () => { File.Move(a, b, true); return File.ReadAllText(b); });
    Try("Move", () => { File.Move(b, a); return File.Exists(a) + " " + File.Exists(b); });
    Try("Copy", () => { File.Copy(a, b, true); return File.ReadAllText(b); });
    Try("Replace", () => { File.Replace(a, b, null); return File.Exists(a) + " " + File.ReadAllText(b); });
    Try("Append", () => { File.AppendAllText(b, "y"); return File.ReadAllText(b); });
    Try("Delete", () => { Directory.Delete(d, true); return Directory.Exists(d); });
}
}
