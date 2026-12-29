#include "display_server_ps5.h"

#include "core/input/input.h"
#include "drivers/vulkan/rendering_context_driver_vulkan.h"
#include "servers/rendering/renderer_rd/renderer_compositor_rd.h"
#include "servers/rendering/rendering_device.h"

#include <cstdio>
#include <cstdlib>

extern "C" int sceSystemServiceHideSplashScreen(void);

// The TV through VK_KHR_display: the 60 Hz mode with the most pixels up to the wanted height.
class RenderingContextDriverVulkanPS5 : public RenderingContextDriverVulkan {
	const char *_get_platform_surface_extension() const override { return VK_KHR_DISPLAY_EXTENSION_NAME; }

protected:
	SurfaceID surface_create(const void *p_platform_data) override {
		VkInstance in = instance_get();
		VkPhysicalDevice pd = VK_NULL_HANDLE;
		VkDisplayPropertiesKHR dp = {};
		VkDisplayModePropertiesKHR dm[16] = {};
		uint32_t n = 1;
		VkResult r = vkEnumeratePhysicalDevices(in, &n, &pd);
		ERR_FAIL_COND_V_MSG(r < 0 || !n, SurfaceID(), vformat("PS5: no graphics device (%d)", (int)r));
		n = 1;
		r = vkGetPhysicalDeviceDisplayPropertiesKHR(pd, &n, &dp);
		ERR_FAIL_COND_V_MSG(r < 0 || !n, SurfaceID(), vformat("PS5: no display (%d)", (int)r));
		n = 16;
		r = vkGetDisplayModePropertiesKHR(pd, dp.display, &n, dm);
		ERR_FAIL_COND_V_MSG(r < 0 || !n, SurfaceID(), vformat("PS5: no display mode (%d)", (int)r));
		const Size2i want = *static_cast<const Size2i *>(p_platform_data);
		uint32_t best = 0;
		int64_t best_score = -1;
		for (uint32_t i = 0; i < n && i < 16; i++) {
			const VkDisplayModeParametersKHR &p = dm[i].parameters;
			fprintf(stderr, "ps5: display mode %u: %ux%u at %.2f Hz\n", i, p.visibleRegion.width, p.visibleRegion.height, p.refreshRate / 1000.0);
			int64_t score = (abs((int)p.refreshRate - 60000) < 200 ? 1000000 : 0) + ((int)p.visibleRegion.height <= want.height ? 100000 + p.visibleRegion.height : 0);
			if (score > best_score) {
				best_score = score;
				best = i;
			}
		}
		extent = dm[best].parameters.visibleRegion;
		VkDisplaySurfaceCreateInfoKHR ci = {};
		ci.sType = VK_STRUCTURE_TYPE_DISPLAY_SURFACE_CREATE_INFO_KHR;
		ci.displayMode = dm[best].displayMode;
		ci.transform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
		ci.globalAlpha = 1.0f;
		ci.alphaMode = VK_DISPLAY_PLANE_ALPHA_OPAQUE_BIT_KHR;
		ci.imageExtent = extent;
		VkSurfaceKHR vk_surface = VK_NULL_HANDLE;
		r = vkCreateDisplayPlaneSurfaceKHR(in, &ci, get_allocation_callbacks(VK_OBJECT_TYPE_SURFACE_KHR), &vk_surface);
		fprintf(stderr, "ps5: mode %u chosen, surface %d\n", best, (int)r);
		ERR_FAIL_COND_V(r != VK_SUCCESS, SurfaceID());
		Surface *surface = memnew(Surface);
		surface->vk_surface = vk_surface;
		return SurfaceID(surface);
	}

public:
	VkExtent2D extent = {};
};

Vector<String> DisplayServerPS5::get_rendering_drivers_func() {
	return { "vulkan" };
}

DisplayServer *DisplayServerPS5::create_func(const String &p_rendering_driver, WindowMode p_mode, VSyncMode p_vsync_mode, uint32_t p_flags, const Vector2i *p_position, const Vector2i &p_resolution, int p_screen, Context p_context, int64_t p_parent_window, Error &r_error) {
	return memnew(DisplayServerPS5(p_vsync_mode, r_error));
}

void DisplayServerPS5::register_ps5_driver() {
	register_create_function("PS5", create_func, get_rendering_drivers_func);
}

Vector<DisplayServer::WindowID> DisplayServerPS5::get_window_list() const {
	return { MAIN_WINDOW_ID };
}

void DisplayServerPS5::window_set_vsync_mode(VSyncMode p_vsync_mode, WindowID p_window) {
	vsync = p_vsync_mode;
	if (context) {
		context->window_set_vsync_mode(MAIN_WINDOW_ID, p_vsync_mode);
	}
}

void DisplayServerPS5::process_events() {
	// The system's start picture stays until a few frames are drawn, so the player doesn't look at a black screen.
	if (frames < 4 && ++frames == 4) {
		fprintf(stderr, "ps5: start picture hidden at %llu ms: 0x%08x\n", (unsigned long long)OS::get_singleton()->get_ticks_msec(), (unsigned)sceSystemServiceHideSplashScreen());
	}
	Input::get_singleton()->flush_buffered_events();
}

DisplayServerPS5::DisplayServerPS5(VSyncMode p_vsync_mode, Error &r_error) {
	r_error = ERR_UNAVAILABLE;
	if (const char *h = getenv("PS5_HEIGHT")) {
		size.height = atoi(h);
	}
	RenderingContextDriverVulkanPS5 *c = memnew(RenderingContextDriverVulkanPS5);
	context = c;
	ERR_FAIL_COND_MSG(c->initialize() != OK, "PS5: Vulkan did not start.");
	ERR_FAIL_COND_MSG(c->window_create(MAIN_WINDOW_ID, &size) != OK, "PS5: no picture on the TV.");
	size = Size2i(c->extent.width, c->extent.height);
	c->window_set_size(MAIN_WINDOW_ID, size.width, size.height);
	window_set_vsync_mode(p_vsync_mode, MAIN_WINDOW_ID);
	device = memnew(RenderingDevice);
	ERR_FAIL_COND_MSG(device->initialize(context, MAIN_WINDOW_ID) != OK, "PS5: the graphics device did not start.");
	device->screen_create(MAIN_WINDOW_ID);
	RendererCompositorRD::make_current();
	fprintf(stderr, "ps5: Vulkan ready at %llu ms, %dx%d\n", (unsigned long long)OS::get_singleton()->get_ticks_msec(), size.width, size.height);
	r_error = OK;
}

DisplayServerPS5::~DisplayServerPS5() {
	if (device) {
		device->screen_free(MAIN_WINDOW_ID);
		memdelete(device);
	}
	if (context) {
		context->window_destroy(MAIN_WINDOW_ID);
		memdelete(context);
	}
}
