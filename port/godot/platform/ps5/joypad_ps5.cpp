#include "joypad_ps5.h"

#include "core/input/input.h"
#include "core/os/os.h"

#include <unistd.h>
#include <cstddef>
#include <cstdio>
#include <cstring>

struct Pad {
	uint32_t buttons;
	uint8_t lx, ly, rx, ry, l2, r2, r0[66];
	int32_t connected;
	uint64_t time_us;
	uint8_t ext[16], generation, r1[15];
};
static_assert(sizeof(Pad) == 120 && offsetof(Pad, connected) == 76, "pad record");

extern "C" {
int sceUserServiceInitialize(const void *);
int sceUserServiceGetInitialUser(int *);
int scePadInit(void);
int scePadOpen(int, int, int, const void *);
int scePadRead(int, Pad *, int);
int scePadClose(int);
int scePadSetVibrationMode(int, int);
int scePadSetVibration(int, const uint8_t *);
}

void JoypadPS5::_open() {
	const uint64_t now = OS::get_singleton()->get_ticks_msec();
	if (now < next_try) {
		return;
	}
	next_try = now + 1000; // the pad service can start later than the app
	int user = -1;
	const int a = sceUserServiceInitialize(nullptr), b = sceUserServiceGetInitialUser(&user), c = scePadInit();
	if (!b) {
		handle = scePadOpen(user, 0, 0, nullptr);
	}
	fprintf(stderr, "ps5: pad service %08x user %08x init %08x open %08x\n", (unsigned)a, (unsigned)b, (unsigned)c, (unsigned)handle);
	if (handle >= 0) {
		scePadSetVibrationMode(handle, 2);
	}
}

// For tests: a file /app0/user/keys lists presses, one a line: buttons (hex, as the pad reports them), frames down, frames up after it.
bool JoypadPS5::_test_buttons() {
	static struct { uint32_t buttons; int down, up; } todo[256];
	static int count = 0, at = 0, frame = 0, n = 0;
	if (at >= count) {
		test_buttons = 0;
		if (++n % 15 || access("/app0/user/keys", F_OK)) {
			return false;
		}
		count = at = frame = 0;
		if (FILE *f = fopen("/app0/user/keys", "r")) {
			while (count < 256 && fscanf(f, "%x %d %d", &todo[count].buttons, &todo[count].down, &todo[count].up) == 3) {
				count++;
			}
			fclose(f);
		}
		unlink("/app0/user/keys");
		if (!count) {
			return false;
		}
	}
	test_buttons = frame < todo[at].down ? todo[at].buttons : 0;
	if (++frame >= todo[at].down + todo[at].up) {
		frame = 0;
		at++;
	}
	return true;
}

void JoypadPS5::process() {
	if (handle < 0) {
		_open();
		if (handle < 0) {
			return;
		}
	}
	Input *input = Input::get_singleton();
	static Pad records[64];
	int n = scePadRead(handle, records, 64);
	if (_test_buttons()) { // for tests, in place of the controller
		memset(&records[0], 0, sizeof(Pad));
		records[0].lx = records[0].ly = records[0].rx = records[0].ry = 128;
		records[0].connected = 1;
		records[0].buttons = test_buttons;
		n = 1;
	}
	for (int i = 0; i < n; i++) { // every record in turn, so a quick press between two frames counts
		Pad p = records[i];
		if (connected != (p.connected != 0)) {
			connected = p.connected != 0;
			fprintf(stderr, "ps5: pad %s\n", connected ? "connected" : "gone");
			input->joy_connection_changed(0, connected, "PS5 Controller", "050000004c050000e60c000000010000");
		}
		if (!connected || (p.buttons & 0x80000000u)) { // gone, or the PS5's own menu has it
			memset(&p, 0, sizeof(p));
			p.lx = p.ly = p.rx = p.ry = 128;
		}
		static const struct { int bit; JoyButton button; } map[] = {
			{ 0, JoyButton::BACK }, { 1, JoyButton::LEFT_STICK }, { 2, JoyButton::RIGHT_STICK }, { 3, JoyButton::START },
			{ 4, JoyButton::DPAD_UP }, { 5, JoyButton::DPAD_RIGHT }, { 6, JoyButton::DPAD_DOWN }, { 7, JoyButton::DPAD_LEFT },
			{ 10, JoyButton::LEFT_SHOULDER }, { 11, JoyButton::RIGHT_SHOULDER }, { 12, JoyButton::Y }, { 13, JoyButton::B },
			{ 14, JoyButton::A }, { 15, JoyButton::X }, { 20, JoyButton::TOUCHPAD }
		};
		for (const auto &m : map) {
			if ((p.buttons ^ buttons) >> m.bit & 1) {
				input->joy_button(0, m.button, p.buttons >> m.bit & 1);
			}
		}
		static int told = 0;
		if (p.buttons != buttons && told++ < 40) {
			fprintf(stderr, "ps5: buttons %06x\n", p.buttons);
		}
		buttons = p.buttons;
		if (i == n - 1) {
			auto stick = [](uint8_t v) { return CLAMP((v - 128) / 127.0f, -1.0f, 1.0f); };
			input->joy_axis(0, JoyAxis::LEFT_X, stick(p.lx));
			input->joy_axis(0, JoyAxis::LEFT_Y, stick(p.ly));
			input->joy_axis(0, JoyAxis::RIGHT_X, stick(p.rx));
			input->joy_axis(0, JoyAxis::RIGHT_Y, stick(p.ry));
			input->joy_axis(0, JoyAxis::TRIGGER_LEFT, p.l2 / 255.0f);
			input->joy_axis(0, JoyAxis::TRIGGER_RIGHT, p.r2 / 255.0f);
		}
	}
	const uint64_t now = OS::get_singleton()->get_ticks_msec(), at = input->get_joy_vibration_timestamp(0);
	if (at != rumble_at) {
		rumble_at = at;
		const Vector2 s = input->get_joy_vibration_strength(0); // x: the weak motor, y: the strong one
		const float d = input->get_joy_vibration_duration(0);
		const uint8_t m[2] = { uint8_t(CLAMP(s.y, 0, 1) * 255), uint8_t(CLAMP(s.x, 0, 1) * 255) };
		scePadSetVibration(handle, m);
		rumble_end = (m[0] || m[1]) && d > 0 ? now + uint64_t(d * 1000) : 0;
	} else if (rumble_end && now > rumble_end) {
		rumble_end = 0;
		const uint8_t m[2] = {};
		scePadSetVibration(handle, m);
	}
}

JoypadPS5::~JoypadPS5() {
	if (handle >= 0) {
		scePadClose(handle);
	}
}
