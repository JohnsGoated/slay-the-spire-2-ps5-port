#pragma once

#include "audio_driver_ps5.h"
#include "joypad_ps5.h"
#include "ps5_library.h"

#include "drivers/unix/os_unix.h"

class OS_PS5 : public OS_Unix {
	MainLoop *main_loop = nullptr;
	AudioDriverPS5 audio_driver;
	JoypadPS5 *joypad = nullptr;

protected:
	void initialize() override;
	void initialize_joypads() override;
	void set_main_loop(MainLoop *p_main_loop) override { main_loop = p_main_loop; }
	void delete_main_loop() override;
	void finalize() override;
	bool _check_internal_feature_support(const String &p_feature) override;

public:
	MainLoop *get_main_loop() const override { return main_loop; }
	// The game and its mods know Windows, macOS, Linux and mobile; to them this is Linux.
	String get_name() const override { return "Linux"; }
	String get_distribution_name() const override { return "PS5"; }
	String get_version() const override { return "12"; }
	String get_model_name() const override { return "PlayStation 5"; }

	// Everything the game writes goes to the title's own folder.
	String data = "/app0/user"; // where the game works; see user_mirror.cpp
	String get_data_path() const override { return data; }
	String get_config_path() const override { return data; }
	String get_cache_path() const override { return data + "/cache"; }
	String get_temp_path() const override { return data + "/tmp"; }
	String get_executable_path() const override { return "/app0/eboot.bin"; }
	String get_system_dir(SystemDir p_dir, bool p_shared_storage = true) const override { return data; }
	String get_unique_id() const override { return "ps5"; }
	Vector<String> get_video_adapter_driver_info() const override { return Vector<String>(); }
	Dictionary get_memory_info() const override;
	int get_processor_count() const override { return 8; }
	Error shell_open(const String &p_uri) override { return ERR_UNAVAILABLE; }

	Error open_dynamic_library(const String &p_path, void *&p_library_handle, GDExtensionData *p_data = nullptr) override;
	Error close_dynamic_library(void *p_library_handle) override { return OK; }
	Error get_dynamic_library_symbol_handle(void *p_library_handle, const String &p_name, void *&p_symbol_handle, bool p_optional = false) override;

	void run();
};
