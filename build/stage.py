# Puts the PS5 game folder together in out/app-game: the program, .NET, the FMOD libraries and the game's own files from the PC install (read only).
import os, shutil, json
R = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")); G = r"C:\Program Files (x86)\Steam\steamapps\common\Slay the Spire 2"; O = R + r"\out\app-game"; J = os.path.join
def cp(a, b):
    os.makedirs(os.path.dirname(b), exist_ok=True); s = os.stat(a)
    if not (os.path.exists(b) and os.stat(b).st_size == s.st_size and int(os.stat(b).st_mtime) == int(s.st_mtime)): shutil.copy2(a, b)
def tree(a, b, keep=lambda n: True):
    for d, _, fs in os.walk(a):
        for f in fs:
            r = os.path.relpath(J(d, f), a)
            if keep(r): cp(J(d, f), J(b, r))
tree(R + r"\out\app-clrtest\sce_sys", O + r"\sce_sys"); tree(R + r"\out\app-clrtest\sce_module", O + r"\sce_module"); tree(R + r"\out\dotnet\shared", O + r"\clr\shared"); tree(R + r"\out\dotnet\icu", O + r"\clr\icu"); tree(R + r"\out\harmonytest", O + r"\clr\harmonytest")
X = R + r"\downloads\fmod-gdextension-6.1.0\x"
for a, b in (("libfmod.so.14.6", "libfmod.so"), ("libfmodstudio.so.14.6", "libfmodstudio.so"), ("libGodotFmod.linux.template_release.x86_64.so", "libGodotFmod.so")): cp(J(X, a), J(O, "lib", b))
for f in ("SlayTheSpire2.pck", "release_info.json"): cp(J(G, f), J(O, f))
D = J(O, "data_sts2_linuxbsd_x86_64"); shared = {f.lower() for f in os.listdir(O + r"\clr\shared")}; src = J(G, "data_sts2_windows_x86_64")
native = {"clretwrc.dll", "clrgc.dll", "clrgcexp.dll", "clrjit.dll", "coreclr.dll", "createdump.exe", "hostfxr.dll", "hostpolicy.dll", "mscorrc.dll", "msquic.dll", "steam_api64.dll"}
def own(n):
    l = n.lower(); return l not in shared and l not in native and not l.startswith(("mscordaccore", "mscordbi", "api-ms", "microsoft.diasymreader")) and "native" not in l and not l.endswith(".xml")
for f in sorted(os.listdir(src)):
    if own(f): cp(J(src, f), J(D, f))
cp(R + r"\src\harmony\Lib.Harmony\bin\Release\net10.0\0Harmony.dll", J(D, "0Harmony.dll"))
open(J(O, "clr", "ps5host.conf"), "w", newline="\n").write("app=/app0/clr/harmonytest/harmonytest.dll\nframework=/app0/clr/shared\nlog_file=/app0/log.txt\nmemory_mb=4096\nheap_hard_limit_mb=2048\ntmp_dir=/download0/tmp\nenv.DOTNET_EnableDiagnostics=0\nenv.DOTNET_GCgen0size=4000000\nenv.DOTNET_TieredPGO=0\nenv.DOTNET_TC_QuickJitForLoops=0\n")
open(J(O, "args.txt"), "w", newline="\n").write("")
print(sorted(os.listdir(D))); print("%.0f MB" % (sum(os.path.getsize(J(d, f)) for d, _, fs in os.walk(O) for f in fs) / 1e6))
