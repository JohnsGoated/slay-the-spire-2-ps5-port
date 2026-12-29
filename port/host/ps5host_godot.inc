
// For the engine: starts .NET with the settings in /app0/clr/ps5host.conf for one game assembly, and gives the function that joins the two.
extern "C" void ps5host_install_crash_reporter() { InstallCrashReporter(); }
extern "C" int ps5host_godot(const char* assembly, const char* name, void** function)
{
    g_startMs = MonotonicMs(); Config cfg; std::string error;
    if (!LoadConfig("/app0/clr/ps5host.conf", cfg, error)) { printf("ps5host: %s\n", error.c_str()); return 2; }
    cfg.app = assembly; g_godotName = name; g_godotFunction = function; EnsureStdFds(); return Run(cfg);
}
// Starts the port's own part inside .NET (port/helper), before the first scene.
extern "C" int ps5host_helper()
{
    int (*start)() = nullptr; const int hr = g_host ? coreclr_create_delegate(g_host, g_domain, "Sts2Port", "Sts2Port.Boot", "Start", (void**)&start) : -1;
    if (hr < 0 || !start) { printf("ps5host: helper not found: 0x%08x\n", (unsigned)hr); return hr; } return start();
}
