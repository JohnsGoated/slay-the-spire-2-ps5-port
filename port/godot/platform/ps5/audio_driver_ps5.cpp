#include "audio_driver_ps5.h"

#include "core/os/os.h"

#include <cstdio>
#include <cstring>

extern "C" {
int sceUserServiceInitialize(const void *);
int sceAudioOutInit(void);
int sceAudioOutOpen(int, int, int, unsigned, unsigned, unsigned);
int sceAudioOutOutput(int, const void *);
int sceAudioOutClose(int);
}

void AudioDriverPS5::_thread_func(void *p_self) {
	AudioDriverPS5 *a = static_cast<AudioDriverPS5 *>(p_self);
	static int32_t mix[512];
	static int16_t out[2][512];
	int k = 0;
	while (a->running.is_set()) {
		int16_t *o = out[k ^= 1];
		if (a->started.is_set()) {
			a->lock();
			a->start_counting_ticks();
			a->audio_server_process(256, mix);
			a->stop_counting_ticks();
			a->unlock();
			for (int i = 0; i < 512; i++) {
				o[i] = mix[i] >> 16;
			}
		} else {
			memset(o, 0, sizeof(out[0]));
		}
		if (sceAudioOutOutput(a->port, o) < 0) { // returns when the block before this one has played
			OS::get_singleton()->delay_usec(5000);
		}
	}
}

Error AudioDriverPS5::init() {
	sceUserServiceInitialize(nullptr);
	const int i = sceAudioOutInit();
	port = sceAudioOutOpen(0xFF, 0, 0, 256, 48000, 1);
	fprintf(stderr, "ps5: sound init 0x%08x, port 0x%08x\n", (unsigned)i, (unsigned)port);
	ERR_FAIL_COND_V(port < 0, ERR_CANT_OPEN);
	running.set();
	thread.start(_thread_func, this);
	return OK;
}

void AudioDriverPS5::finish() {
	if (port >= 0) {
		running.clear();
		thread.wait_to_finish();
		sceAudioOutClose(port);
		port = -1;
	}
}
