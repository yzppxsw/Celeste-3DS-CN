// util.h - declarations from core/util.cpp that other modules use.
#pragma once

static inline float sineIn(float t) { return 0.0f - (float)cos((float)M_PI / 2.0f * t) + 1.0f; }
struct Reader {
	const uint8_t *d; size_t n, p = 0;
	Reader(const uint8_t *d, size_t n) : d(d), n(n) {}
	template <class T> T get() { T v; memcpy(&v, d + p, sizeof(T)); p += sizeof(T); return v; }
	std::string str() { int l = d[p++]; std::string s((const char *)d + p, l); p += l; return s; }
};
extern int logHead , logCount;
void game_log(const char *fmt, ...);
extern int drawCalls;
extern int deathCount;
