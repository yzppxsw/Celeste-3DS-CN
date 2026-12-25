// util.cpp - Reader (binary asset parsing), the on-screen event log and stats.
// (Split out of game.cpp; ported from the decompiled Celeste 1.4.0.0 like the rest.)
#include "game_internal.h"

// ------------------------------------------------------------------ logging / stats
static char logLines[GAME_LOG_LINES][64];
int logHead = 0, logCount = 0;
void game_log(const char *fmt, ...) {
	char buf[64];
	va_list a; va_start(a, fmt); vsnprintf(buf, sizeof buf, fmt, a); va_end(a);
	snprintf(logLines[logHead], sizeof logLines[0], "%5d %s", frameCounter, buf);
	extern bool logQuiet;
	if (!logQuiet) plat_log("[%d] %s\n", frameCounter, buf);
	logHead = (logHead + 1) % GAME_LOG_LINES; if (logCount < GAME_LOG_LINES) logCount++;
}
int game_log_lines(const char **out, int max) {
	int n = logCount < max ? logCount : max;
	for (int i = 0; i < n; i++) out[i] = logLines[(logHead - n + i + GAME_LOG_LINES) % GAME_LOG_LINES];
	return n;
}
int drawCalls = 0;
int deathCount = 0;
bool logQuiet = false;
