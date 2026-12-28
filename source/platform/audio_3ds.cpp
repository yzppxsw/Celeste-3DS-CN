// audio_3ds.cpp - 3DS audio backend: DSP-ADPCM voices on ndsp (plain libctru + the user's dspfirm.cdc by default).
//
//   (default)        plain libctru ndsp; needs the user's sdmc:/3ds/dspfirm.cdc (no file = the game runs silent)
//   -DAUDIO_OPENDSP  OpenDSP: opendspInit()/opendspExit() replace ndspInit()/ndspExit(), no firmware dump (make AUDIO=opendsp)
//
// The game side (source/audio/audio.cpp) is a 1:1 port of Celeste's Audio class; this file only provides the
// voice/asset primitives declared in platform.h (plat_snd_*). Assets come from tools/audio (sfx.idx +
// sfx.pack in romfs:/audio/, see tools/audio/convert_sfx.py for the layout).
#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <vector>
#ifdef AUDIO_OPENDSP
#include <opendsp.h>
#endif
#include "platform/platform.h"

#ifdef CELESTE_DEBUG
// profiling builds: synchronous SFX loads (main-thread file reads)
int g_dbgSfxLoads = 0; unsigned g_dbgSfxBytes = 0; double g_dbgSfxMs = 0, g_dbgSfxMaxMs = 0;
#endif
bool plat_mus_init(); void plat_mus_exit(); void plat_mus_update(float dt); void plat_mus_resume();

namespace {

#pragma pack(push, 1)
struct EvRec { uint32_t hash, first; uint16_t n, flags; uint32_t axis[3]; float minD, maxD; };
struct VarRec { uint32_t snd; float val[3]; };
struct SndRec {
	uint32_t off, samples; uint16_t rate; uint8_t chans, flags;
	int16_t coefs[2][16];
	uint32_t stride;
};
#pragma pack(pop)
static_assert(sizeof(SndRec) == 80 && sizeof(EvRec) == 32 && sizeof(VarRec) == 16, "sfx.idx records");

constexpr int NCH = 24;
constexpr int SFX_RESERVED_CH = 8; // keep a guaranteed SFX pool even under the densest music events
constexpr int MUSIC_CHANNEL_CAP = NCH - SFX_RESERVED_CH;
constexpr size_t CACHE_BUDGET = 3u << 20; // linear-heap bytes for decoded-on-demand SFX data

bool g_ok = false;
bool g_dspInit = false;
std::vector<EvRec> g_ev;
std::vector<VarRec> g_var;
std::vector<SndRec> g_snd;
FILE *g_pack = nullptr;

// SFX data is read by a loader thread: a first-time sound used to block the frame on an fseek + fread of the romfs pack (20+ stalls per
// chapter, up to 35 ms in the profile). flag: nullptr = resident; *flag 1 = loading (not evictable), 0 = ready, 2 = failed.
struct CacheEnt { int snd; void *mem; uint32_t size; int refs; uint32_t stamp; volatile int *flag; };
FILE *g_packW = nullptr;                                 // the loader thread's own handle
struct SfxJob { void *mem; uint32_t off, size; volatile int *flag; };
SfxJob g_sfxq[64]; uint32_t g_sfxHead = 0, g_sfxTail = 0;
LightSemaphore g_sfxSem; LightLock g_sfxLock; Thread g_sfxThread = nullptr; volatile bool g_sfxQuit = false;
void sfxWorker(void *) {
	for (;;) {
		LightSemaphore_Acquire(&g_sfxSem, 1);
		if (g_sfxQuit) break;
		LightLock_Lock(&g_sfxLock); SfxJob j = g_sfxq[g_sfxHead++ & 63]; LightLock_Unlock(&g_sfxLock);
		bool ok = g_packW && fseek(g_packW, (long)j.off, SEEK_SET) == 0 && fread(j.mem, 1, j.size, g_packW) == j.size;
		if (ok) DSP_FlushDataCache(j.mem, j.size);
		__atomic_store_n(j.flag, ok ? 0 : 2, __ATOMIC_RELEASE);
	}
}
std::vector<CacheEnt> g_cache;
size_t g_cacheBytes = 0;
uint32_t g_stamp = 0;

struct Voice {
	uint32_t gen = 0;
	bool used = false;
	bool loop = false; uint32_t age = 0; // a looping event (never stolen) / start order (the oldest one-shot is stolen when the pool is full)
	float lp = 0; bool pending = false; float pvol = 1, ppan = 0, ppitch = 1; // waiting for its SFX data (the loader thread): the DSP setup runs in plat_snd_update
	int ch[2] = {-1, -1};
	int nch = 0;
	int snd = -1;
	bool paused = false;
	ndspWaveBuf wb[2];
	ndspAdpcmData ad[2];
};
Voice g_voice[NCH];
bool g_chBusy[NCH];
bool g_headphones = false;
ndspInterpType outputInterp() {
	return g_headphones ? NDSP_INTERP_POLYPHASE : NDSP_INTERP_LINEAR;
}

// Change the final mix in place. Keep the source channels and queued samples
// intact so plugging in headphones restores stereo at the current position.
void updateAudioRoute(bool force) {
	static unsigned poll = 0;
	if (!force && ++poll < 12) return;
	poll = 0;
	bool plugged = false;
	if (R_FAILED(DSP_GetHeadphoneStatus(&plugged))) plugged = osIsHeadsetConnected();
	if (!force && plugged == g_headphones) return;
	g_headphones = plugged;
	ndspSetOutputMode(plugged ? NDSP_OUTPUT_STEREO : NDSP_OUTPUT_MONO);
	for (int ch = 0; ch < NCH; ++ch) if (g_chBusy[ch]) ndspChnSetInterp(ch, outputInterp());
}

uint32_t fnv1a(const char *s) {
	uint32_t h = 0x811C9DC5u;
	for (; *s; s++) h = (h ^ (uint8_t)*s) * 0x01000193u;
	return h;
}

// Gives the idle SFX data back to the linear heap (entries no voice references and no queued read still fills); they are re-read from the pack on the next use.
// main_3ds.cpp calls this before it gives up on an atlas / style page import, so the SFX cache never starves the graphics. Returns the bytes freed. Main thread only (like cacheGet).
size_t cacheTrimIdle() {
	size_t freed = 0;
	for (size_t i = 0; i < g_cache.size();) {
		CacheEnt &c = g_cache[i];
		if (c.refs == 0 && !(c.flag && __atomic_load_n(c.flag, __ATOMIC_ACQUIRE) == 1)) { linearFree(c.mem); g_cacheBytes -= c.size; freed += c.size; delete[] c.flag; g_cache.erase(g_cache.begin() + (long)i); }
		else i++;
	}
	if (freed) plat_log("SFX cache trimmed: %uK freed\n", (unsigned)(freed >> 10));
	return freed;
}

CacheEnt *cacheGet(int snd) {
	for (auto &c : g_cache) if (c.snd == snd) { c.stamp = ++g_stamp; return &c; }
	const SndRec &s = g_snd[snd];
	uint32_t size = s.stride * s.chans;
	// evict least recently used, unreferenced entries until it fits
	while (g_cacheBytes + size > CACHE_BUDGET) {
		int victim = -1;
		for (size_t i = 0; i < g_cache.size(); i++)
			if (g_cache[i].refs == 0 && !(g_cache[i].flag && __atomic_load_n(g_cache[i].flag, __ATOMIC_ACQUIRE) == 1) && (victim < 0 || g_cache[i].stamp < g_cache[victim].stamp)) victim = (int)i;
		if (victim < 0) break;
		linearFree(g_cache[victim].mem); g_cacheBytes -= g_cache[victim].size; delete[] g_cache[victim].flag;
		g_cache.erase(g_cache.begin() + victim);
	}
	void *mem = linearAlloc(size);
	if (!mem) { cacheTrimIdle(); mem = linearAlloc(size); } // the cache must not starve itself: drop every idle entry and try once more
	if (!mem) { static int drops = 0; if (drops++ < 8) plat_log("SFX %d dropped: linearAlloc(%uK) failed, %uK linear free\n", snd, (unsigned)(size >> 10), (unsigned)(linearSpaceFree() >> 10)); return nullptr; }
	if (g_sfxThread) { // queue the read; the caller starts the voice once *flag is 0
		volatile int *flag = new int[1]; *flag = 1;
		g_cache.push_back({snd, mem, size, 0, ++g_stamp, flag}); g_cacheBytes += size;
		LightLock_Lock(&g_sfxLock); g_sfxq[g_sfxTail++ & 63] = {mem, s.off, size, flag}; LightLock_Unlock(&g_sfxLock);
		LightSemaphore_Release(&g_sfxSem, 1);
		return &g_cache.back();
	}
#ifdef CELESTE_DEBUG
	u64 dbgT0 = svcGetSystemTick();
#endif
	fseek(g_pack, (long)s.off, SEEK_SET);
	if (fread(mem, 1, size, g_pack) != size) { linearFree(mem); return nullptr; }
#ifdef CELESTE_DEBUG
	{ double m = (svcGetSystemTick() - dbgT0) * 1000.0 / SYSCLOCK_ARM11; g_dbgSfxLoads++; g_dbgSfxBytes += size; g_dbgSfxMs += m; if (m > g_dbgSfxMaxMs) g_dbgSfxMaxMs = m; }
#endif
	DSP_FlushDataCache(mem, size);
	g_cache.push_back({snd, mem, size, 0, ++g_stamp, nullptr});
	g_cacheBytes += size;
	return &g_cache.back();
}

void releaseVoice(Voice &v) {
	for (int i = 0; i < v.nch; i++) {
		ndspChnWaveBufClear(v.ch[i]);
		g_chBusy[v.ch[i]] = false;
	}
	for (auto &c : g_cache) if (c.snd == v.snd && c.refs > 0) { c.refs--; break; }
	v.used = false; v.nch = 0; v.gen++;
}

bool voiceDone(Voice &v) {
	if (v.pending) return false;
	for (int i = 0; i < v.nch; i++)
		if (v.wb[i].status != NDSP_WBUF_DONE) return false;
	return true;
}

int allocChannels(int n, int *out) { // SFX: from the top of the 24-channel pool
	int got = 0;
	for (int c = NCH - 1; c >= 0 && got < n; c--) if (!g_chBusy[c]) out[got++] = c;
	return got == n ? n : 0;
}
int allocChannelsLow(int n, int *out) { // streamed music: from the bottom
	int got = 0;
	for (int c = 0; c < MUSIC_CHANNEL_CAP && got < n; c++) if (!g_chBusy[c]) out[got++] = c;
	return got == n ? n : 0;
}

// Background readers get their own application core on a New 3DS when available, so
// an SFX read or the next music chunk is not scheduled behind a long render frame.
Thread audioWorker(ThreadFunc f, size_t stack, int prio) {
	bool isNew = false;
	APT_CheckNew3DS(&isNew);
	if (isNew) { Thread t = threadCreate(f, nullptr, stack, prio, 2, false); if (t) return t; }
	return threadCreate(f, nullptr, stack, prio, -2, false);
}

float g_sfxVol = 1.f, g_musVol = 1.f; // Audio.SfxVolume / Audio.MusicVolume (Settings, 0..1)
void applyMix(Voice &v, float vol, float pan) {
	vol *= g_sfxVol;
	// pan -1..1; mono: equal-power; stereo pair: balance
	for (int i = 0; i < v.nch; i++) {
		float mix[12] = {0};
		if (v.nch == 1) {
			float a = (pan + 1.0f) * (float)M_PI / 4.0f;
			mix[0] = vol * cosf(a); mix[1] = vol * sinf(a);
		} else if (i == 0) mix[0] = vol * (pan > 0 ? 1.0f - pan : 1.0f);
		else mix[1] = vol * (pan < 0 ? 1.0f + pan : 1.0f);
		ndspChnSetMix(v.ch[i], mix);
	}
}

} // namespace
size_t plat_snd_cache_trim() { return cacheTrimIdle(); } // platform.h

bool plat_snd_init() {
	if (g_ok) return true;
	Result r =
#ifdef AUDIO_OPENDSP
		opendspInit();
#else
		ndspInit();
#endif
	if (R_FAILED(r)) { plat_log("audio: dsp init failed 0x%08lx (sdmc:/3ds/dspfirm.cdc missing?)\n", r); return false; }
	g_dspInit = true;
	updateAudioRoute(true);
	// sdmc:/3ds/celeste3ds/audio/ wins, else romfs:/audio/; neither = the game runs silent
	static const char *dirs[] = {
#ifdef CELESTE_REMOTE
		"sdmc:/3ds/hwtest/celeste/assets/audio/",
#endif
		"sdmc:/3ds/celeste3ds/audio/", "romfs:/audio/"};
	const char *dir = nullptr; FILE *f = nullptr;
	for (const char *d : dirs) { char p[96]; snprintf(p, sizeof p, "%ssfx.idx", d); if ((f = fopen(p, "rb"))) { dir = d; break; } }
	if (!f) { plat_log("audio: sfx.idx not found (silent)\n"); return false; }
	char packPath[96]; snprintf(packPath, sizeof packPath, "%ssfx.pack", dir);
	char magic[4]; uint32_t ns = 0, ne = 0, nv = 0;
	if (fread(magic, 1, 4, f) != 4 || memcmp(magic, "CAS2", 4) || fread(&ns, 4, 1, f) != 1 || fread(&ne, 4, 1, f) != 1 || fread(&nv, 4, 1, f) != 1) { fclose(f); return false; }
	g_ev.resize(ne); g_snd.resize(ns); g_var.resize(nv);
	bool ok = fread(g_ev.data(), sizeof(EvRec), ne, f) == ne && fread(g_var.data(), sizeof(VarRec), nv, f) == nv &&
		fread(g_snd.data(), sizeof(SndRec), ns, f) == ns;
	fclose(f);
	g_pack = fopen(packPath, "rb");
	g_ok = ok && g_pack;
	if (g_ok) { // the SFX loader thread (own file handle, one priority step below the game thread)
		g_packW = fopen(packPath, "rb");
		LightSemaphore_Init(&g_sfxSem, 0, 64); LightLock_Init(&g_sfxLock); g_sfxQuit = false; g_sfxHead = g_sfxTail = 0;
		s32 prio = 0x30; svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
		if (g_packW) g_sfxThread = audioWorker(sfxWorker, 16 * 1024, prio + 1 > 0x3F ? 0x3F : prio + 1);
	}
	if (g_ok && plat_snd_find("event:/char/dialogue/madeline") < 0) // a pack from the browser converter / an old render set: every textbox is silent
		plat_log("audio: %ssfx.idx has no dialogue voices (event:/char/dialogue/*): dialogue will be silent, see AUDIO.md\n", dir);
	if (g_ok) plat_mus_init(); // music is optional: no pack on the SD card = silent music
	return g_ok;
}

void plat_snd_exit() {
	if (!g_dspInit) return;
	for (auto &v : g_voice) if (v.used) { v.pending = false; releaseVoice(v); }
	plat_mus_exit();
	if (g_sfxThread) { // let the queued reads finish, then stop the loader
		for (auto &c : g_cache) while (c.flag && __atomic_load_n(c.flag, __ATOMIC_ACQUIRE) == 1) svcSleepThread(1000000);
		g_sfxQuit = true; LightSemaphore_Release(&g_sfxSem, 1); threadJoin(g_sfxThread, U64_MAX); threadFree(g_sfxThread); g_sfxThread = nullptr;
	}
	if (g_packW) { fclose(g_packW); g_packW = nullptr; }
	for (auto &c : g_cache) { linearFree(c.mem); delete[] c.flag; }
	g_cache.clear(); g_cacheBytes = 0;
	if (g_pack) { fclose(g_pack); g_pack = nullptr; }
#ifdef AUDIO_OPENDSP
	opendspExit();
#else
	ndspExit();
#endif
	g_dspInit = false; g_ok = false;
}

int plat_snd_find(const char *path) {
	if (!g_ok || !path) return -1;
	uint32_t h = fnv1a(path);
	size_t lo = 0, hi = g_ev.size();
	while (lo < hi) {
		size_t mid = (lo + hi) / 2;
		if (g_ev[mid].hash < h) lo = mid + 1; else hi = mid;
	}
	return (lo < g_ev.size() && g_ev[lo].hash == h) ? (int)lo : -1;
}

bool plat_snd_info(int ev, bool *loop, bool *is3d, float *minD, float *maxD) {
	if (ev < 0 || ev >= (int)g_ev.size()) return false;
	if (loop) *loop = g_ev[ev].flags & 1;
	if (is3d) *is3d = g_ev[ev].flags & 2;
	if (minD) *minD = g_ev[ev].minD;
	if (maxD) *maxD = g_ev[ev].maxD;
	return true;
}

static void startVoice(Voice &v, CacheEnt *c, float vol, float pan, float pitch);
int plat_snd_start(int ev, float vol, float pan, float pitch, const uint32_t *phash, const float *pval, int np) {
	if (!g_ok || ev < 0 || ev >= (int)g_ev.size()) return -1;
	// reap finished voices first, then find a free slot (steal the oldest if none)
	int slot = -1;
	for (int i = 0; i < NCH; i++) if (g_voice[i].used && voiceDone(g_voice[i])) releaseVoice(g_voice[i]);
	// the 24 DSP channels are shared with the music stems: when no voice or channel is free, the oldest playing one-shot sound gives its own up
	// (FMOD has far more voices than the DSP, so the original never drops a new sound for a full mixer)
	auto stealOldest = []() {
		Voice *victim = nullptr;
		for (auto &v : g_voice) if (v.used && !v.loop && !v.pending && (!victim || v.age < victim->age)) victim = &v;
		if (victim) releaseVoice(*victim);
		return victim != nullptr;
	};
	for (;;) { for (int i = 0; i < NCH; i++) if (!g_voice[i].used) { slot = i; break; } if (slot >= 0 || !stealOldest()) break; }
	if (slot < 0) return -1;
	const EvRec &e = g_ev[ev];
	// variant whose branched parameter values are nearest to the instance's (unset parameters read 0)
	int snd = -1; float bestD = 1e30f;
	for (int k = 0; k < e.n; k++) {
		const VarRec &vr = g_var[e.first + k];
		float d = 0;
		for (int a = 0; a < 3; a++) {
			if (!e.axis[a]) continue;
			float want = 0;
			for (int p = 0; p < np; p++) if (phash[p] == e.axis[a]) want = pval[p];
			d += fabsf(vr.val[a] - want);
		}
		if (d < bestD) { bestD = d; snd = (int)vr.snd; }
	}
	if (snd < 0) return -1;
	const SndRec &s = g_snd[snd];
	int chs[2];
	while (!allocChannels(s.chans, chs)) if (!stealOldest()) return -1;
	CacheEnt *c = cacheGet(snd);
	if (!c) return -1;
	c->refs++;
	Voice &v = g_voice[slot];
	static uint32_t ageCounter = 0;
	v.used = true; v.snd = snd; v.nch = s.chans; v.paused = false; v.pending = false; v.lp = 0.f; v.loop = (e.flags & 1) != 0; v.age = ++ageCounter;
	v.pvol = vol; v.ppan = pan; v.ppitch = pitch; // kept for plat_snd_resume
	for (int i = 0; i < s.chans; i++) { v.ch[i] = chs[i]; g_chBusy[chs[i]] = true; }
	if (c->flag && __atomic_load_n(c->flag, __ATOMIC_ACQUIRE) != 0) { // still loading: hold the channels, start in plat_snd_update
		v.pending = true; v.pvol = vol; v.ppan = pan; v.ppitch = pitch;
		for (int i = 0; i < 2; i++) memset(&v.wb[i], 0, sizeof v.wb[i]);
		return (int)((v.gen << 8) | (uint32_t)slot);
	}
	startVoice(v, c, vol, pan, pitch);
	return (int)((v.gen << 8) | (uint32_t)slot);
}

static void applyLp(Voice &v) { for (int i = 0; i < v.nch; i++) { if (v.lp > 0.f) { ndspChnIirMonoSetParamsLowPassFilter(v.ch[i], v.lp); ndspChnIirMonoSetEnable(v.ch[i], true); } else ndspChnIirMonoSetEnable(v.ch[i], false); } }
static void startVoice(Voice &v, CacheEnt *c, float vol, float pan, float pitch) { // the DSP side of plat_snd_start
	const SndRec &s = g_snd[v.snd];
	for (int i = 0; i < s.chans; i++) {
		int ch = v.ch[i];
		ndspChnReset(ch);
		ndspChnSetInterp(ch, outputInterp());
		ndspChnSetRate(ch, s.rate * pitch);
		ndspChnSetFormat(ch, NDSP_FORMAT_MONO_ADPCM);
		ndspChnSetAdpcmCoefs(ch, (u16 *)s.coefs[i]);
		memset(&v.wb[i], 0, sizeof v.wb[i]);
		const uint8_t *d = (const uint8_t *)c->mem + (size_t)s.stride * i;
		v.ad[i].index = d[0]; v.ad[i].history0 = 0; v.ad[i].history1 = 0;
		v.wb[i].data_adpcm = (u8 *)d;
		v.wb[i].nsamples = s.samples;
		v.wb[i].looping = s.flags & 1;
		v.wb[i].adpcm_data = &v.ad[i];
		v.wb[i].status = NDSP_WBUF_DONE;
	}
	applyMix(v, vol, pan); if (v.lp > 0.f) applyLp(v);
	for (int i = 0; i < v.nch; i++) ndspChnWaveBufAdd(v.ch[i], &v.wb[i]);
	if (v.paused) for (int i = 0; i < v.nch; i++) ndspChnSetPaused(v.ch[i], true);
}

static Voice *lookup(int id) {
	if (id < 0) return nullptr;
	Voice &v = g_voice[id & 0xFF];
	return (v.used && v.gen == ((uint32_t)id >> 8)) ? &v : nullptr;
}

void plat_snd_voice(int id, float vol, float pan, float pitch) {
	Voice *v = lookup(id); if (!v) return;
	v->pvol = vol; v->ppan = pan; v->ppitch = pitch;
	if (v->pending) return;
	applyMix(*v, vol, pan);
	for (int i = 0; i < v->nch; i++) ndspChnSetRate(v->ch[i], g_snd[v->snd].rate * pitch);
}

void plat_snd_lowpass(int id, float f0) { Voice *v = lookup(id); if (!v || v->lp == f0) return; v->lp = f0; if (!v->pending) applyLp(*v); }

void plat_snd_stop(int id) { Voice *v = lookup(id); if (v) releaseVoice(*v); }

bool plat_snd_active(int id) {
	Voice *v = lookup(id);
	if (!v) return false;
	if (v->pending) return true;
	if (voiceDone(*v)) { releaseVoice(*v); return false; }
	return true;
}

void plat_snd_pause(int id, bool p) {
	Voice *v = lookup(id); if (!v || v->paused == p) return;
	v->paused = p;
	if (v->pending) return; // applied when the voice starts
	for (int i = 0; i < v->nch; i++) ndspChnSetPaused(v->ch[i], p);
}

void plat_set_volumes(float music, float sfx) { g_musVol = music < 0.f ? 0.f : music > 1.f ? 1.f : music; g_sfxVol = sfx < 0.f ? 0.f : sfx > 1.f ? 1.f : sfx; }
void plat_snd_update() {
	if (!g_ok) return;
	updateAudioRoute(false);
	plat_mus_update(1.0f / 60.0f);
	for (auto &v : g_voice) {
		if (!v.used || !v.pending) continue;
		CacheEnt *c = nullptr; for (auto &e : g_cache) if (e.snd == v.snd) { c = &e; break; }
		if (!c) { v.pending = false; releaseVoice(v); continue; }
		int f = c->flag ? __atomic_load_n(c->flag, __ATOMIC_ACQUIRE) : 0;
		if (f == 1) continue;
		if (f == 2) { v.pending = false; releaseVoice(v); continue; }
		v.pending = false; startVoice(v, c, v.pvol, v.ppan, v.ppitch);
	}
	for (auto &v : g_voice) if (v.used && !v.pending && voiceDone(v)) releaseVoice(v);
}

// After sleep / wake the DSP side is brought up again by libctru/OpenDSP, but the channel state the game configured (format, ADPCM coefficients, mix,
// rate, queued wave buffers) is not something this code can assume survived. Called from the main loop a couple of frames after APTHOOK_ONWAKEUP:
// looping SFX are restarted from their start, one-shot SFX (sub-second) are dropped, and every music stem is reconfigured and refilled (see plat_mus_resume).
void plat_snd_resume() {
	if (!g_ok) return;
	updateAudioRoute(true);
	for (auto &v : g_voice) {
		if (!v.used || v.pending) continue;
		CacheEnt *c = nullptr; for (auto &e : g_cache) if (e.snd == v.snd) { c = &e; break; }
		if (!c || !(g_snd[v.snd].flags & 1) || (c->flag && __atomic_load_n(c->flag, __ATOMIC_ACQUIRE) != 0)) { releaseVoice(v); continue; }
		startVoice(v, c, v.pvol, v.ppan, v.ppitch);
	}
	plat_mus_resume();
}

#include "platform/audio_music.inc"
