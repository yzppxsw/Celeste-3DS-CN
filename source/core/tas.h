// tas.h - declarations from core/tas.cpp that other modules use.
#pragma once

struct Tas {
	std::vector<uint16_t> frames; // bit0 L 1 R 2 U 3 D 4 A 5 Y 6 X 7 B 8 grab
	struct Sync { std::string room; int frame; };
	std::vector<Sync> syncs; // per-room resync points (assisted mode only)
	bool active = false, assisted = false; int cursor = 0;
	std::vector<std::string> visited;
};
extern Tas tas;
int game_tas_cursor();
#if defined(CELESTE_DEBUG) || !defined(__3DS__)
Input tasInput();
#endif
#if !(defined(CELESTE_DEBUG) || !defined(__3DS__))
Input tasInput();
#endif
