# Small changes to Godot's own files for the PS5; safe to run again.
import sys, os
G = sys.argv[1]
def patch(path, *pairs):
    p = os.path.join(G, path); t = open(p).read(); o = t
    for old, new in pairs:
        if new in t: continue
        assert t.count(old) == 1, (path, t.count(old), old); t = t.replace(old, new)
    if t != o: open(p, "w").write(t); print("patched", path)
patch("drivers/vulkan/rendering_context_driver_vulkan.cpp",
    ("Error RenderingContextDriverVulkan::initialize() {", '#ifdef PS5_ENABLED\nextern "C" VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vk_icdGetInstanceProcAddr(VkInstance, const char *);\n#endif\n\nError RenderingContextDriverVulkan::initialize() {'),
    ("#ifdef USE_VOLK\n	if (volkInitialize() != VK_SUCCESS) {", "#ifdef PS5_ENABLED\n	volkInitializeCustom((PFN_vkGetInstanceProcAddr)vk_icdGetInstanceProcAddr); // the driver is part of the program\n#elif defined(USE_VOLK)\n	if (volkInitialize() != VK_SUCCESS) {"))
patch("modules/mono/mono_gd/gd_mono.cpp",
    ("void GDMono::initialize() {\n", '#ifdef PS5_ENABLED\n// .NET is part of the program (port/host): starts it for the game\'s assembly and gives the function that joins it to the engine.\nextern "C" int ps5host_godot(const char *p_assembly, const char *p_name, void **r_function);\n#endif\n\nvoid GDMono::initialize() {\n'),
    ("	if (load_hostfxr(hostfxr_dll_handle)) {\n", '#ifdef PS5_ENABLED\n	const String ps5_name = Path::get_csharp_project_name();\n	const int ps5_rc = ps5host_godot(GodotSharpDirs::get_api_assemblies_dir().path_join(ps5_name + ".dll").utf8().get_data(), ps5_name.utf8().get_data(), (void **)&godot_plugins_initialize);\n	ERR_FAIL_COND_MSG(ps5_rc != 0 || !godot_plugins_initialize, vformat(".NET: could not start (0x%x)", ps5_rc));\n	runtime_initialized = true;\n	if (false) {\n#else\n	if (load_hostfxr(hostfxr_dll_handle)) {\n#endif\n'),
    ("	} else {\n#if !defined(TOOLS_ENABLED)\n		if (load_coreclr(coreclr_dll_handle)) {", "#ifdef PS5_ENABLED\n	}\n#else\n	} else {\n#if !defined(TOOLS_ENABLED)\n		if (load_coreclr(coreclr_dll_handle)) {"),
    ('		ERR_FAIL_MSG(".NET: Failed to load hostfxr");\n#endif\n	}\n\n	int32_t interop_funcs_size', '		ERR_FAIL_MSG(".NET: Failed to load hostfxr");\n#endif\n	}\n#endif // PS5_ENABLED\n\n	int32_t interop_funcs_size'),
    ("#if defined(UNIX_ENABLED) && !defined(MACOS_ENABLED) && !defined(APPLE_EMBEDDED_ENABLED)\n	// Managed code can", "#if defined(UNIX_ENABLED) && !defined(MACOS_ENABLED) && !defined(APPLE_EMBEDDED_ENABLED) && !defined(PS5_ENABLED)\n	// Managed code can"))
patch("drivers/unix/thread_posix.cpp", ("#ifdef PTHREAD_BSD_SET_NAME\n	pthread_set_name_np", "#if defined(PTHREAD_BSD_SET_NAME) || defined(PS5_ENABLED)\n	pthread_set_name_np"))
patch("drivers/unix/os_unix.cpp", ("Error OS_Unix::get_entropy(uint8_t *r_buffer, int p_bytes) {\n#if defined(UNIX_GET_ENTROPY)", "Error OS_Unix::get_entropy(uint8_t *r_buffer, int p_bytes) {\n#ifdef PS5_ENABLED\n	arc4random_buf(r_buffer, p_bytes);\n#elif defined(UNIX_GET_ENTROPY)"))
patch("drivers/unix/thread_posix.cpp", ('#include "core/string/ustring.h"', '#include "core/string/ustring.h"\n#ifdef PS5_ENABLED\n#include <pthread_np.h>\n#endif'))
patch("servers/rendering/renderer_rd/storage_rd/texture_storage.cpp", ('		WARN_PRINT(vformat("Image format %s not supported by hardware', '#ifndef PS5_ENABLED // hundreds of the game\'s images are RGBFloat\n		WARN_PRINT(vformat("Image format %s not supported by hardware'), ('Image::get_format_name(image->get_format())));\n', 'Image::get_format_name(image->get_format())));\n#endif\n'))
patch("modules/mono/godotsharp_dirs.cpp", ("			api_assemblies_dir = data_dir_root;\n		}\n#endif // ANDROID_ENABLED", '#ifdef PS5_ENABLED\n			if (getenv("PS5_GAME_DATA")) { // the player\'s copy of the game, found at the start\n				data_dir_root = getenv("PS5_GAME_DATA");\n			}\n#endif\n			api_assemblies_dir = data_dir_root;\n		}\n#endif // ANDROID_ENABLED'))
