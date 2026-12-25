// tas.cpp - TAS playback (test instrument).
// (Split out of game.cpp; ported from the decompiled Celeste 1.4.0.0 like the rest.)
// ------------------------------------------------------------------ TAS playback
#include "game_internal.h"
Tas tas;

#if defined(CELESTE_DEBUG) || !defined(__3DS__) // TAS playback is a test instrument: compiled out of normal 3DS builds
bool game_tas_load(const char *name, bool assisted) {
	size_t n; uint8_t *d = plat_load(name, &n);
	if (!d || memcmp(d, "CTAS", 4)) { game_log("no TAS file"); return false; }
	Reader r(d, n); r.p = 4;
	r.get<int32_t>(); int count = r.get<int32_t>();
	tas.frames.resize(count); memcpy(tas.frames.data(), d + r.p, count * 2); r.p += count * 2;
	tas.syncs.clear();
	int ns = r.p + 4 <= n ? r.get<int32_t>() : 0;
	for (int i = 0; i < ns; i++) { Tas::Sync s; s.room = r.str(); s.frame = r.get<int32_t>(); tas.syncs.push_back(s); }
	free(d);
	tas.active = true; tas.assisted = assisted; tas.cursor = 0; tas.visited.clear();
	tas.visited.push_back(map.rooms[curRoom].name);
	game_log("TAS %d frames%s", count, assisted ? " assisted" : "");
	return true;
}
#else
bool game_tas_load(const char *, bool) { return false; }
#endif
bool game_tas_running() { return tas.active; }
void game_tas_set_cursor(int c) { tas.cursor = c; }
int game_tas_cursor() { return tas.cursor; }

#if defined(CELESTE_DEBUG) || !defined(__3DS__)
Input tasInput() {
	Input in = {};
	if (tas.cursor >= (int)tas.frames.size()) {
		if (tas.active) { tas.active = false; game_log("TAS ended in %s", map.rooms[curRoom].name.c_str()); }
		return in;
	}
	uint16_t b = tas.frames[tas.cursor++];
	in.left = b & 1; in.right = b & 2; in.up = b & 4; in.down = b & 8;
	in.jump = b & 16; in.jump2 = b & 32; in.dash = b & 64; in.dash2 = b & 128; in.grab = b & 256; in.start = b & 512;
	return in;
}
#else
Input tasInput() { return Input(); }
#endif
