// The first time an effect is drawn, the graphics driver has to build its shader, which can take a second. So on the first start all of the game's
// effects are drawn once, very small and out of sight; the driver keeps the results in the app's own storage.
using System; using System.Collections.Generic; using System.IO; using System.Linq; using System.Threading; using System.Threading.Tasks; using Godot;

namespace Sts2Port;
static class Effects
{
    const string Folder = "/download0/shaders"; const int AtOnce = 10; static string _mark; static bool _started;
    static List<string> _todo; static readonly List<string> _loading = new(); static readonly Queue<(ulong, Node)> _shown = new(); static readonly HashSet<ulong> _seen = new();
    static SubViewport _view; static CanvasLayer _cover; static Label _text; static ProgressBar _bar; static int _next, _drawn; static ulong _t0; static Window _root;
    public static void Go(Node any)
    {
        if (_started || !Directory.Exists(Folder)) return; _started = true; string v = "0"; try { v = File.GetLastWriteTimeUtc(Godot.OS.GetExecutablePath()).Ticks + "-" + new FileInfo(System.Environment.GetEnvironmentVariable("PS5_GAME_DATA") + "/sts2.dll").Length; } catch { }
        _mark = Folder + "/effects-ready"; if (File.Exists(_mark) && File.ReadAllText(_mark) == v) return; _version = v; _root = any.GetTree().Root; _t0 = Time.GetTicksMsec();
        _view = new SubViewport { Size = new Vector2I(64, 64), RenderTargetUpdateMode = SubViewport.UpdateMode.Always, Disable3D = true }; _root.CallDeferred(Node.MethodName.AddChild, _view);
        _cover = new CanvasLayer { Layer = 128 }; var back = new ColorRect { Color = new Color(0.03f, 0.04f, 0.07f, 0.94f) }; back.SetAnchorsPreset(Control.LayoutPreset.FullRect); _cover.AddChild(back);
        var box = new VBoxContainer(); box.SetAnchorsPreset(Control.LayoutPreset.Center); box.GrowHorizontal = Control.GrowDirection.Both; box.GrowVertical = Control.GrowDirection.Both; box.AddThemeConstantOverride("separation", 24); back.AddChild(box);
        _text = new Label { Text = "First start: preparing the game's effects", HorizontalAlignment = HorizontalAlignment.Center }; _text.AddThemeFontSizeOverride("font_size", 40); box.AddChild(_text); _bar = new ProgressBar { CustomMinimumSize = new Vector2(900, 30), ShowPercentage = false }; box.AddChild(_bar);
        var note = new Label { Text = "This happens once, and again after an update.", HorizontalAlignment = HorizontalAlignment.Center, Modulate = new Color(1, 1, 1, 0.6f) }; note.AddThemeFontSizeOverride("font_size", 26); box.AddChild(note);
        _root.CallDeferred(Node.MethodName.AddChild, _cover); _root.GuiDisableInput = true;
        Task.Run(() => { var l = new List<string>(); try { Find("res://", l); } catch (Exception e) { Boot.Say("effects: " + e.Message); } Volatile.Write(ref _todo, l); });
        any.GetTree().ProcessFrame += Frame;
    }
    static string _version;
    static void Find(string dir, List<string> l)
    {
        foreach (var f in ResourceLoader.ListDirectory(dir))
        {
            var p = dir + f; if (f.EndsWith("/")) { if (dir != "res://" || f is "scenes/" or "materials/" or "shaders/" or "backgrounds/" or "animations/") Find(p, l); continue; }
            if (f.EndsWith(".tres") && p.Contains("material")) l.Add(p); else if (f.EndsWith(".tscn") && !p.Contains("/debug/")) { var t = Godot.FileAccess.GetFileAsString(p); if (t.Contains("ParticleProcessMaterial") || t.Contains("ShaderMaterial") || t.Contains("CanvasItemMaterial")) l.Add(p); }
        }
    }
    static void Frame()
    {
        var todo = Volatile.Read(ref _todo); if (todo == null) return; ulong now = Engine.GetProcessFrames();
        try
        {
            while (_shown.Count > 0 && _shown.Peek().Item1 + 4 < now) _shown.Dequeue().Item2.QueueFree();
            while (_loading.Count < AtOnce && _next < todo.Count) { var p = todo[_next++]; if (ResourceLoader.LoadThreadedRequest(p) == Error.Ok) _loading.Add(p); }
            ulong until = Time.GetTicksMsec() + 30;
            for (int i = _loading.Count - 1; i >= 0 && Time.GetTicksMsec() < until; i--)
            {
                var st = ResourceLoader.LoadThreadedGetStatus(_loading[i]); if (st == ResourceLoader.ThreadLoadStatus.InProgress) continue; var p = _loading[i]; _loading.RemoveAt(i);
                if (st == ResourceLoader.ThreadLoadStatus.Loaded) try { Show(ResourceLoader.LoadThreadedGet(p)); } catch (Exception e) { Boot.Say("effect " + p + ": " + e.Message); }
            }
            _bar.MaxValue = Math.Max(1, todo.Count); _bar.Value = _next - _loading.Count;
        }
        catch (Exception e) { Boot.Say("effects: " + e); _next = todo.Count; _loading.Clear(); }
        if (_next < todo.Count || _loading.Count > 0 || _shown.Count > 0) return;
        ((SceneTree)Engine.GetMainLoop()).ProcessFrame -= Frame; _view.QueueFree(); _cover.QueueFree(); _root.GuiDisableInput = false; try { File.WriteAllText(_mark, _version); } catch { }
        Boot.Say($"effects prepared: {_drawn} from {todo.Count} files in {Time.GetTicksMsec() - _t0} ms");
    }
    static void Show(Resource r)
    {
        if (r is Material m) { if (m is not ParticleProcessMaterial) Rect(m); return; }
        if (r is not PackedScene s) return; var st = s.GetState();
        for (int n = 0; n < st.GetNodeCount(); n++)
        {
            Material look = null; Material move = null; Texture2D tex = null; string type = st.GetNodeType(n);
            for (int k = 0; k < st.GetNodePropertyCount(n); k++) switch ((string)st.GetNodePropertyName(n, k)) { case "material": look = st.GetNodePropertyValue(n, k).AsGodotObject() as Material; break; case "process_material": move = st.GetNodePropertyValue(n, k).AsGodotObject() as Material; break; case "texture": tex = st.GetNodePropertyValue(n, k).AsGodotObject() as Texture2D; break; }
            if (move != null && _seen.Add(move.GetInstanceId())) Put(new GpuParticles2D { ProcessMaterial = move, Material = look, Texture = tex, Amount = 4, Lifetime = 0.5, Position = new Vector2(32, 32), Emitting = true });
            else if (look != null && _seen.Add(look.GetInstanceId())) Rect(look);
        }
    }
    static void Rect(Material m) { if (m is not (ShaderMaterial or CanvasItemMaterial) || (m is ShaderMaterial { Shader: { } sh } && sh.GetMode() != Shader.Mode.CanvasItem)) return; Put(new ColorRect { Material = m, Size = new Vector2(16, 16) }); Put(new Sprite2D { Material = m, Texture = _white ??= ImageTexture.CreateFromImage(Image.CreateEmpty(8, 8, false, Image.Format.Rgba8)), Position = new Vector2(40, 40) }); }
    static Texture2D _white;
    static void Put(Node n) { _view.AddChild(n); _shown.Enqueue((Engine.GetProcessFrames(), n)); _drawn++; }
}
