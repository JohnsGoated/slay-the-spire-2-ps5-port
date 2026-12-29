#pragma once

#include "core/os/mutex.h"
#include "core/os/thread.h"
#include "core/templates/safe_refcount.h"
#include "servers/audio_server.h"

// The console's main output: 48 kHz stereo, 16 bit, blocks of 256.
class AudioDriverPS5 : public AudioDriver {
	Mutex mutex;
	Thread thread;
	SafeFlag running, started;
	int port = -1;

	static void _thread_func(void *p_self);

public:
	const char *get_name() const override { return "PS5"; }
	Error init() override;
	void start() override { started.set(); }
	int get_mix_rate() const override { return 48000; }
	SpeakerMode get_speaker_mode() const override { return SPEAKER_MODE_STEREO; }
	float get_latency() override { return 512 / 48000.0f; }
	void lock() override { mutex.lock(); }
	void unlock() override { mutex.unlock(); }
	void finish() override;
};
