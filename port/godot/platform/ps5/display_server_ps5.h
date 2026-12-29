#pragma once

#include "servers/display_server_headless.h"

class RenderingContextDriver;
class RenderingDevice;

// One full screen window on the TV. Everything a TV doesn't have (mouse shape, clipboard, more windows) stays as in the headless display.
class DisplayServerPS5 : public DisplayServerHeadless {
	GDSOFTCLASS(DisplayServerPS5, DisplayServerHeadless);

	RenderingContextDriver *context = nullptr;
	RenderingDevice *device = nullptr;
	Size2i size = Size2i(1920, 1080);
	VSyncMode vsync = VSYNC_ENABLED;
	Callable text_callback, rect_callback, event_callback;
	int frames = 0;
	String clipboard;

	static Vector<String> get_rendering_drivers_func();
	static DisplayServer *create_func(const String &p_rendering_driver, WindowMode p_mode, VSyncMode p_vsync_mode, uint32_t p_flags, const Vector2i *p_position, const Vector2i &p_resolution, int p_screen, Context p_context, int64_t p_parent_window, Error &r_error);

public:
	bool has_feature(Feature p_feature) const override { return p_feature == FEATURE_CLIPBOARD; }
	String get_name() const override { return "PS5"; }
	int get_screen_count() const override { return 1; }
	Size2i screen_get_size(int p_screen = SCREEN_OF_MAIN_WINDOW) const override { return size; }
	Rect2i screen_get_usable_rect(int p_screen = SCREEN_OF_MAIN_WINDOW) const override { return Rect2i(Point2i(), size); }
	float screen_get_refresh_rate(int p_screen = SCREEN_OF_MAIN_WINDOW) const override { return 60; }
	Vector<WindowID> get_window_list() const override;
	void window_attach_instance_id(ObjectID p_instance, WindowID p_window = MAIN_WINDOW_ID) override { instance = p_instance; }
	ObjectID window_get_attached_instance_id(WindowID p_window = MAIN_WINDOW_ID) const override { return instance; }
	void window_set_rect_changed_callback(const Callable &p_callable, WindowID p_window = MAIN_WINDOW_ID) override { rect_callback = p_callable; }
	void window_set_window_event_callback(const Callable &p_callable, WindowID p_window = MAIN_WINDOW_ID) override { event_callback = p_callable; }
	void window_set_input_text_callback(const Callable &p_callable, WindowID p_window = MAIN_WINDOW_ID) override { text_callback = p_callable; }
	int window_get_current_screen(WindowID p_window = MAIN_WINDOW_ID) const override { return 0; }
	Size2i window_get_size(WindowID p_window = MAIN_WINDOW_ID) const override { return size; }
	Size2i window_get_size_with_decorations(WindowID p_window = MAIN_WINDOW_ID) const override { return size; }
	WindowMode window_get_mode(WindowID p_window = MAIN_WINDOW_ID) const override { return WINDOW_MODE_FULLSCREEN; }
	void window_set_vsync_mode(VSyncMode p_vsync_mode, WindowID p_window = MAIN_WINDOW_ID) override;
	VSyncMode window_get_vsync_mode(WindowID p_window) const override { return vsync; }
	bool window_can_draw(WindowID p_window = MAIN_WINDOW_ID) const override { return true; }
	bool can_any_window_draw() const override { return true; }
	void clipboard_set(const String &p_text) override { clipboard = p_text; }
	String clipboard_get() const override { return clipboard; }
	void process_events() override;

	static void register_ps5_driver();
	DisplayServerPS5(VSyncMode p_vsync_mode, Error &r_error);
	~DisplayServerPS5();

private:
	ObjectID instance;
};
