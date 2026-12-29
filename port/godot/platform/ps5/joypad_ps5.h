#pragma once

#include <cstdint>

class JoypadPS5 {
	int handle = -1;
	uint64_t next_try = 0, rumble_at = 0, rumble_end = 0;
	uint32_t buttons = 0, test_buttons = 0;
	bool connected = false;

	void _open();
	bool _test_buttons();

public:
	void process();
	~JoypadPS5();
};
