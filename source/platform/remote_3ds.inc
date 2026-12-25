// The hardware test hooks (make REMOTE=1), included by main_3ds.cpp. Test builds only: never in a release.
// The link, crash and hang handling, frame metrics and screenshots come from the ctr-hwtest repo (console/hwtarget.h, found
// through the Makefile's HWLINK); this file connects it to the game: the autorun script, the status fields and the exits.
#include "hwtarget.c"

static bool remoteScripted = false; // lines from the PC are being run

static void remoteLog(const char *s) { hwtLog(s); }
static void remotePhase(const char *p) { hwtPhase(p); }
static void remoteFields(char *out, size_t n) {
	snprintf(out, n, "room=%s\nbench=%d\nasset_format=%d\n", game_room_name(), bench.on ? 1 : bench.done ? 2 : 0, (int)ASSET_FORMAT_VERSION);
}
static void remoteStatus(char *out, size_t n) { game_status(out, n); }
static void remoteBoot() { // first thing in main()
	static const HwtConfig config = {"celeste", remoteFields, remoteStatus, plat_snd_exit, 0, 0, 0};
	hwtInit(&config);
}
static void remoteFrameStart() { // before the autorun step
	if (hwtAborted()) { autoRun.pc = autoRun.lines.size(); autoRun.left = 0; autoRun.waitAck = false; bench.on = false; }
	for (char line[256]; hwtLine(line, sizeof line);) autoRun.lines.push_back(line);
	if (!autoRun.lines.empty()) autoRun.on = true;
	remoteScripted = autoRun.pc < autoRun.lines.size() || autoRun.left > 0 || bench.on || game_tas_running();
	hwtBusy(remoteScripted);
}
static void remoteFrameEnd(double upd, double aud, double build, double gpu, bool resumed) {
	if (resumed) hwtResumed();
	hwtMetric("update_ms", upd); hwtMetric("audio_ms", aud); hwtMetric("build_ms", build); hwtMetric("gpu_ms", gpu); hwtMetric("draws", drawCalls);
	hwtFrameDone();
}
