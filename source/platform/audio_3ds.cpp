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
#include "perf_log.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <vector>
#include <utility>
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
size_t cacheBudget() { return (plat_low_power() ? 3u : 6u) << 20; }

bool g_ok = false;
bool g_dspInit = false;
std::vector<EvRec> g_ev;
std::vector<VarRec> g_var;
std::vector<SndRec> g_snd;
FILE *g_pack = nullptr;

// SFX data is read by a loader thread: a first-time sound used to block the frame on an fseek + fread of the romfs pack (20+ stalls per
// chapter, up to 35 ms in the profile). flag: nullptr = resident; *flag 1 = loading (not evictable), 0 = ready, 2 = failed.
struct CacheEnt { int snd; void *mem; uint32_t size; int refs; uint32_t stamp; volatile int *flag; bool frequent = false; };
FILE *g_packW = nullptr;                                 // the loader thread's own handle
// Large looping ambience: publish the first 1.79 s per channel before
// fetching the rest. The linear buffer stays pinned until the read completes.
constexpr uint32_t INTRO_BYTES = 32u << 10;
constexpr uint32_t INTRO_SAMPLES = INTRO_BYTES / 8 * 14;
struct SfxJob { void *mem; uint32_t off, size; volatile int *flag; uint32_t introChannels; bool requested; uint32_t done = 0; u64 started = 0; };
struct SoundIncident {
	PerfScene from, to;
	int snd;
	unsigned wait, io, dispatch;
	const char *kind;
};
static SoundIncident incidents[512];
static unsigned incidentCount;
struct SfxStats {
	unsigned otherMax = 0, playMax = 0, beginCount = 0;
	int otherSound = -1, playSound = -1;
	 int worstSound = -1; unsigned deferred = 0, stereoReclaims = 0, worstIo = 0, worstDispatch = 0, ioSlow = 0, dispatchSlow = 0, requests = 0, immediate = 0, shortDelays = 0, overtakes = 0, early = 0, late = 0, worstBytes = 0, reads = 0, errors = 0, queueFull = 0, stolen = 0, dropped = 0, delayed = 0, warmed = 0; uint64_t maxReadMs = 0, cacheMisses = 0, maxReadyMs = 0; };
SfxStats g_sfxStats;
SfxJob g_sfxq[64]; uint32_t g_sfxHead = 0, g_sfxTail = 0;
LightSemaphore g_sfxSem; LightLock g_sfxLock; Thread g_sfxThread = nullptr; bool g_sfxQuit = false;
void sfxWorker(void *) {
	// Keep the partially read job in the queue. Consume one semaphore token
	// per completed job, even when a short sound overtakes an ambience file.
	const uint32_t block = plat_low_power() ? INTRO_BYTES : INTRO_BYTES / 2;
	uint32_t position = 0;
	unsigned bypasses = 0;
	for (;;) {
		LightSemaphore_Acquire(&g_sfxSem, 1);
		if (__atomic_load_n(&g_sfxQuit, __ATOMIC_ACQUIRE)) break;
		for (;;) {
			LightLock_Lock(&g_sfxLock);
			SfxJob &head = g_sfxq[g_sfxHead & 63];
			bool promoted = false;
			if (bypasses < 3 && (!head.requested || head.size - head.done > block)) {
				for (uint32_t i = g_sfxHead + 1; i != g_sfxTail; ++i) {
					SfxJob &other = g_sfxq[i & 63];
					if (!other.requested || other.size > (64u << 10)) continue;
					if (head.requested && other.size >= head.size - head.done) continue;
					// Preserve the interrupted ambience job at the front of the remaining queue.
					SfxJob next = other;
					for (uint32_t j = i; j != g_sfxHead; --j) g_sfxq[j & 63] = g_sfxq[(j - 1) & 63];
					head = next;
					promoted = true;
					++bypasses;
					++g_sfxStats.overtakes;
					break;
				}
			}
			LightLock_Unlock(&g_sfxLock);
			// The producer only appends and cannot wrap over this occupied slot.
			if (!promoted) bypasses = 0;
			if (!head.done) head.started = osGetTime();
			uint32_t n = head.size - head.done;
			if (n > block) n = block;
			// Planar stereo layout. Read L0, R0, then the two tails.
			uint32_t dst = head.done;
			if (head.introChannels == 2) {
				const uint32_t stride = head.size / 2;
				if (head.done >= INTRO_BYTES && head.done < 2 * INTRO_BYTES) dst = stride + head.done - INTRO_BYTES;
				else if (head.done >= 2 * INTRO_BYTES && head.done < stride + INTRO_BYTES) {
					dst -= INTRO_BYTES;
					if (n > stride - dst) n = stride - dst;
				}
			}
			const uint32_t offset = head.off + dst;
			bool ok = (position == offset || fseek(g_packW, (long)offset, SEEK_SET) == 0) &&
				fread((u8 *)head.mem + dst, 1, n, g_packW) == n;
			if (ok) {
				position = offset + n;
				head.done += n;
				if (head.done == head.introChannels * INTRO_BYTES) {
					for (unsigned c = 0; c < head.introChannels; ++c)
						DSP_FlushDataCache((u8 *)head.mem + c * (head.size / head.introChannels), INTRO_BYTES);
					head.flag[2] = (int)osGetTime();
					__atomic_store_n(head.flag + 1, 1, __ATOMIC_RELEASE);
				}
				if (head.done < head.size) continue;
				DSP_FlushDataCache(head.mem, head.size);
			} else {
				position = UINT32_MAX;
				clearerr(g_packW);
				g_sfxStats.errors++;
			}
			u64 end = osGetTime();
			g_sfxStats.reads++;
			if (end > head.started && end - head.started > g_sfxStats.maxReadMs)
				g_sfxStats.maxReadMs = end - head.started;
			if (!head.introChannels) head.flag[2] = (int)end;
			__atomic_store_n(head.flag, ok ? 0 : 2, __ATOMIC_RELEASE);
			LightLock_Lock(&g_sfxLock);
			++g_sfxHead;
			LightLock_Unlock(&g_sfxLock);
			break;
		}
	}
}
std::vector<CacheEnt> g_cache;
size_t g_cacheBytes = 0;
uint32_t g_stamp = 0;

struct Voice {
	uint32_t gen = 0;
	bool used = false;
	bool loop = false; uint32_t age = 0; // a looping event (never stolen) / start order (the oldest one-shot is stolen when the pool is full)
	float lp = 0; bool pending = false; u64 pendingAt = 0; float pvol = 1, ppan = 0, ppitch = 1; // waiting for its SFX data (the loader thread): the DSP setup runs in plat_snd_update
	int ch[2] = {-1, -1};
	int nch = 0;
	int snd = -1;
	bool paused = false;
	bool intro = false, splitLoop = false;
	bool beginSound = false;
	PerfScene request = {};
	ndspWaveBuf wb[2], tail[2], repeat[2];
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

CacheEnt *cacheGet(int snd, bool requested = false) {
	for (auto it = g_cache.begin(); it != g_cache.end(); ++it) if (it->snd == snd) {
		if (!it->flag || __atomic_load_n(it->flag, __ATOMIC_ACQUIRE) != 2) {
			it->stamp = ++g_stamp;
			if (requested && it->flag && __atomic_load_n(it->flag, __ATOMIC_ACQUIRE) == 1) {
				LightLock_Lock(&g_sfxLock);
				for (uint32_t n = 0; n < g_sfxTail - g_sfxHead; ++n) {
					auto &job = g_sfxq[(g_sfxHead + n) & 63];
					if (job.flag == it->flag) { job.requested = true; break; }
				}
				LightLock_Unlock(&g_sfxLock);
			}
			return &*it;
		}
		if (it->refs) return nullptr;
		linearFree(it->mem); g_cacheBytes -= it->size; delete[] it->flag;
		g_cache.erase(it);
		break;
	}
	// Single producer. Only the worker can change the occupancy before enqueue.
	if (g_sfxThread) {
		LightLock_Lock(&g_sfxLock);
		bool full = g_sfxTail - g_sfxHead >= 64;
		LightLock_Unlock(&g_sfxLock);
		if (full) { g_sfxStats.queueFull++; return nullptr; }
	}
	g_sfxStats.cacheMisses++;
	const SndRec &s = g_snd[snd];
	uint32_t size = s.stride * s.chans;
	// evict least recently used, unreferenced entries until it fits
	while (g_cacheBytes + size > cacheBudget()) {
		int victim = -1;
		for (size_t i = 0; i < g_cache.size(); i++) {
			const auto &c = g_cache[i];
			if (c.refs || (c.flag && __atomic_load_n(c.flag, __ATOMIC_ACQUIRE) == 1)) continue;
			if (victim < 0 || (c.frequent != g_cache[victim].frequent ? !c.frequent : c.stamp < g_cache[victim].stamp))
				victim = (int)i;
		}
		if (victim < 0) break;
		linearFree(g_cache[victim].mem); g_cacheBytes -= g_cache[victim].size; delete[] g_cache[victim].flag;
		g_cache.erase(g_cache.begin() + victim);
	}
	void *mem = linearAlloc(size);
	if (!mem) { cacheTrimIdle(); mem = linearAlloc(size); } // the cache must not starve itself: drop every idle entry and try once more
	if (!mem) { static int drops = 0; if (drops++ < 8) plat_log("SFX %d dropped: linearAlloc(%uK) failed, %uK linear free\n", snd, (unsigned)(size >> 10), (unsigned)(linearSpaceFree() >> 10)); return nullptr; }
	if (g_sfxThread) { // queue the read; the caller starts the voice once *flag is 0
		volatile int *flag = new int[3]{1, 0, 0}; // state, intro ready, first playable time (low 32 bits of ms)
		const unsigned intro = (s.flags & 1) && s.samples > 4 * INTRO_SAMPLES && s.stride >= 4 * INTRO_BYTES ? s.chans : 0;
		g_cache.push_back({snd, mem, size, 0, ++g_stamp, flag}); g_cacheBytes += size;
		LightLock_Lock(&g_sfxLock); g_sfxq[g_sfxTail++ & 63] = {mem, s.off, size, flag, intro, requested}; LightLock_Unlock(&g_sfxLock);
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

static int soundVariant(const EvRec &e, const uint32_t *phash, const float *pval, int np) {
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
	return snd;
}

// Preload one UI or movement sound at a time, yielding to demand reads and texture loads.
unsigned warmIndex = 0;
void warmMovement() {
	static const char *names[] = {
		"event:/ui/main/rollover_down", "event:/ui/main/rollover_up",
		"event:/ui/main/savefile_rollover_down", "event:/ui/main/savefile_rollover_up",
		"event:/ui/main/whoosh_savefile_in", "event:/ui/main/savefile_rollover_first",
		"event:/ui/main/savefile_begin", "event:/ui/main/button_select", "event:/ui/main/button_back",
		"event:/ui/game/pause", "event:/ui/game/unpause",
		"jump", "dash_red_left", "dash_red_right", "revive", "death", "predeath",
		"dash_pink_left", "dash_pink_right", "jump_wall_left", "jump_wall_right",
		"jump_climb_left", "jump_climb_right", "jump_super", "jump_superwall", "grab_letgo",
		"event:/game/general/key_get", "event:/game/general/strawberry_get",
		"event:/game/general/diamond_touch", "event:/game/general/spring", "event:/game/general/touchswitch_any",
		"event:/game/03_resort/platform_vert_start", "event:/game/03_resort/platform_vert_end",
		"event:/game/03_resort/door_wood_open", "event:/game/03_resort/door_wood_close",
		"event:/game/05_mirror_temple/redbooster_enter", "event:/game/05_mirror_temple/redbooster_dash",
		"event:/game/05_mirror_temple/redbooster_end", "event:/game/05_mirror_temple/redbooster_reappear",
		"event:/game/05_mirror_temple/swapblock_move"
	};
	// Frequent tile materials from the chapter .surf files, including hot/cold Core.
	static const char *actions[] = {"footstep", "landing", "grab", "handhold"};
	static const float surfaces[] = {4, 8, 23, 13, 44, 33, 40, 3, 7, 36, 37, 0, 25};
	constexpr unsigned basic = sizeof names / sizeof *names;
	constexpr unsigned kinds = sizeof actions / sizeof *actions;
	if (!g_sfxThread || plat_low_power() || warmIndex >= basic + kinds * (sizeof surfaces / sizeof *surfaces)) return;
	if (warmIndex >= basic && (g_reduceDecor || linearSpaceFree() < (7u << 20))) return;
	for (auto &c : g_cache) if (c.flag && __atomic_load_n(c.flag, __ATOMIC_ACQUIRE) == 1) return;
	char path[80];
	unsigned i = warmIndex++;
	const char *name = i < basic ? names[i] : actions[(i - basic) % kinds];
	const bool fullPath = !strncmp(name, "event:/", 7);
	snprintf(path, sizeof path, "%s%s", fullPath ? "" : "event:/char/madeline/", name);
	int ev = plat_snd_find(path);
	if (ev < 0) return;
	static const uint32_t surface = fnv1a("surface_index");
	const float value = i < basic ? 0.f : surfaces[(i - basic) / kinds];
	unsigned snd = soundVariant(g_ev[ev], &surface, &value, 1);
	if (snd >= g_snd.size()) return;
	const auto &s = g_snd[snd];
	size_t bytes = s.stride * s.chans;
	if (bytes > ((fullPath ? 192u : 128u) << 10)) return;
	for (auto &c : g_cache) if (c.snd == (int)snd) {
		if (i < basic || bytes <= (16u << 10)) c.frequent = true;
		return;
	}
	if (g_cacheBytes + bytes > cacheBudget() || linearSpaceFree() < bytes + (6u << 20)) return;
	if (auto *c = cacheGet(snd)) {
		c->frequent = i < basic || bytes <= (16u << 10);
		++g_sfxStats.warmed;
	}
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
	if (v.pending || v.intro) return false;
	for (int i = 0; i < v.nch; i++)
		if ((v.splitLoop ? v.repeat[i] : v.wb[i]).status != NDSP_WBUF_DONE) return false;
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
size_t plat_snd_cache_trim() {
	size_t freed = cacheTrimIdle();
	if (freed) warmIndex = 0;
	return freed;
} // platform.h

void plat_prefetch_ambience(const char *path) {
	if (!g_sfxThread || !path || !*path || plat_low_power()) return;
	const int ev = plat_snd_find(path);
	if (ev < 0) return;
	const int snd = soundVariant(g_ev[ev], nullptr, nullptr, 0);
	if (snd < 0 || snd >= (int)g_snd.size()) return;
	const auto &s = g_snd[snd];
	const size_t bytes = s.stride * s.chans;
	if (bytes > cacheBudget() || linearSpaceFree() < bytes + (6u << 20)) return;
	cacheGet(snd);
}

bool plat_snd_init() {
	if (g_ok) return true;
	g_sfxStats = {}; warmIndex = incidentCount = 0;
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
	if (g_ok) { // the SFX loader thread (own file handle, same priority as music)
		g_packW = fopen(packPath, "rb");
		LightSemaphore_Init(&g_sfxSem, 0, 64); LightLock_Init(&g_sfxLock); g_sfxQuit = false; g_sfxHead = g_sfxTail = 0;
		s32 prio = 0x30; svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
		if (g_packW && !plat_low_power()) setvbuf(g_packW, nullptr, _IOFBF, 16u << 10);
		if (g_packW) g_sfxThread = audioWorker(sfxWorker, 16 * 1024, prio > 0x18 ? prio - 1 : prio);
	}
	if (g_ok && plat_snd_find("event:/char/dialogue/madeline") < 0) // a pack from the browser converter / an old render set: every textbox is silent
		plat_log("audio: %ssfx.idx has no dialogue voices (event:/char/dialogue/*): dialogue will be silent, see AUDIO.md\n", dir);
	if (g_ok) plat_mus_init(); // music is optional: no pack on the SD card = silent music
	return g_ok;
}

void plat_snd_exit() {
	if (!g_dspInit) {
		if (FILE *f = fopen(AUDIO_LOG, "w")) { writePerfHeader(f); fprintf(f, "dsp=0\n"); fclose(f); }
		return;
	}
	for (auto &v : g_voice) if (v.used) { v.pending = false; releaseVoice(v); }
	plat_mus_exit();
	if (g_sfxThread) { // let the queued reads finish, then stop the loader
		for (auto &c : g_cache) while (c.flag && __atomic_load_n(c.flag, __ATOMIC_ACQUIRE) == 1) svcSleepThread(1000000);
		__atomic_store_n(&g_sfxQuit, true, __ATOMIC_RELEASE); LightSemaphore_Release(&g_sfxSem, 1); threadJoin(g_sfxThread, U64_MAX); threadFree(g_sfxThread); g_sfxThread = nullptr;
	}
	if (g_sfxStats.reads || g_sfxStats.cacheMisses) {
		if (FILE *f = fopen(AUDIO_LOG, "a")) {
			fprintf(f, "sfx_reads=%u sfx_errors=%u sfx_cache_misses=%llu sfx_max_load_ms=%llu sfx_max_ready_ms=%llu sfx_cache_kb=%u budget_kb=%u warmed=%u delayed_50ms=%u stolen=%u dropped=%u queue_full=%u worst_sound=%d worst_bytes=%u early_loops=%u late_tails=%u\n",
				(unsigned)g_sfxStats.reads, (unsigned)g_sfxStats.errors, (unsigned long long)g_sfxStats.cacheMisses,
				(unsigned long long)g_sfxStats.maxReadMs, (unsigned long long)g_sfxStats.maxReadyMs, (unsigned)(g_cacheBytes >> 10),
				(unsigned)(cacheBudget() >> 10), g_sfxStats.warmed, g_sfxStats.delayed, g_sfxStats.stolen, g_sfxStats.dropped, g_sfxStats.queueFull, g_sfxStats.worstSound, g_sfxStats.worstBytes, g_sfxStats.early, g_sfxStats.late);
			fprintf(f, "sfx_requests=%u immediate=%u short_delayed_50ms=%u priority_reads=%u\n",
				g_sfxStats.requests, g_sfxStats.immediate, g_sfxStats.shortDelays, g_sfxStats.overtakes);
			fprintf(f, "deferred_channels=%u stereo_reclaims=%u\n", g_sfxStats.deferred, g_sfxStats.stereoReclaims);
			fprintf(f, "queue_read_ge50ms=%u dispatch_ge50ms=%u worst_queue_read_ms=%u worst_dispatch_ms=%u\n",
				g_sfxStats.ioSlow, g_sfxStats.dispatchSlow, g_sfxStats.worstIo, g_sfxStats.worstDispatch);
			fprintf(f, "max_except_start_ms=%u other_sound=%d same_room_play_max_ms=%u play_sound=%d deferred_start_count=%u incident_overflow=%u\n",
			        g_sfxStats.otherMax, g_sfxStats.otherSound, g_sfxStats.playMax, g_sfxStats.playSound,
			        g_sfxStats.beginCount, incidentCount > 512 ? incidentCount - 512 : 0);
			for (unsigned i = incidentCount > 512 ? incidentCount - 512 : 0; i < incidentCount; ++i) {
				const auto &r = incidents[i % 512];
				fprintf(f, "incident=%s sound=%d frame=%u..%u from=%s,%d,%d to=%s,%d,%d crossed_load=%d",
				        r.kind, r.snd, r.from.frame, r.to.frame, r.from.phase, r.from.map, r.from.room,
				        r.to.phase, r.to.map, r.to.room, r.from.loadSerial != r.to.loadSerial);
				if (r.wait) fprintf(f, " wait_ms=%u queue_read_ms=%u dispatch_ms=%u dominant=%s", r.wait, r.io, r.dispatch,
				                    r.io > r.dispatch ? "queue_read" : r.io < r.dispatch ? "dispatch" : "mixed");
				fputc('\n', f);
			}
			fclose(f);
		}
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
// Prefer an inaudible voice, then a single pair over two separate victims.
static bool reclaimVoice(int needed) {
	Voice *victim = nullptr;
	int best = 100;
	for (auto &v : g_voice) {
		if (!v.used || v.loop || v.pending) continue;
		if (voiceDone(v)) { releaseVoice(v); return true; }
		int rank = (v.pvol <= 0.f ? 0 : 2) + (v.nch < needed);
		if (!victim || rank < best || (rank == best && v.age < victim->age)) {
			victim = &v;
			best = rank;
		}
	}
	if (!victim) return false;
	if (needed == 2 && victim->nch == 2) ++g_sfxStats.stereoReclaims;
	++g_sfxStats.stolen;
	releaseVoice(*victim);
	return true;
}

static bool acquireSfxChannels(Voice &v) {
	const int count = g_snd[v.snd].chans;
	while (!allocChannels(count, v.ch)) {
		int free = 0, available = 0;
		for (bool busy : g_chBusy) if (!busy) ++free;
		for (const auto &other : g_voice)
			if (other.used && !other.loop && !other.pending) available += other.nch;
		if (free + available < count || !reclaimVoice(count - free)) {
			++g_sfxStats.dropped;
			releaseVoice(v);
			return false;
		}
	}
	v.nch = count;
	for (int i = 0; i < count; ++i) g_chBusy[v.ch[i]] = true;
	v.pending = false;
	return true;
}

int plat_snd_start(int ev, float vol, float pan, float pitch, const uint32_t *phash, const float *pval, int np) {
	if (!g_ok || ev < 0 || ev >= (int)g_ev.size()) return -1;
	for (auto &v : g_voice) if (v.used && voiceDone(v)) releaseVoice(v);
	const EvRec &e = g_ev[ev];
	int snd = soundVariant(e, phash, pval, np);
	if (snd < 0) return -1;
	const SndRec &s = g_snd[snd];
	++g_sfxStats.requests;
	CacheEnt *c = cacheGet(snd, true);
	if (!c) { g_sfxStats.dropped++; return -1; }
	if (!plat_low_power() && c->size <= (16u << 10)) c->frequent = true;
	int slot = -1;
	do {
		for (int i = 0; i < NCH; ++i) if (!g_voice[i].used) { slot = i; break; }
	} while (slot < 0 && reclaimVoice(s.chans));
	if (slot < 0) { ++g_sfxStats.dropped; return -1; }
	c->refs++;
	Voice &v = g_voice[slot];
	static uint32_t ageCounter = 0;
	v.used = true; v.intro = false; v.snd = snd; v.nch = 0; v.paused = false; v.pending = true; v.lp = 0.f; v.loop = (e.flags & 1) != 0; v.age = ++ageCounter;
	v.pvol = vol; v.ppan = pan; v.ppitch = pitch; // kept for plat_snd_resume
	if (c->flag && __atomic_load_n(c->flag, __ATOMIC_ACQUIRE) != 0) {
		// Pin the cache entry, but leave the DSP channels available until playback.
		++g_sfxStats.deferred;
		v.request = perfScene();
		v.beginSound = e.hash == fnv1a("event:/ui/main/button_climb");
		v.pendingAt = osGetTime();
		return (int)((v.gen << 8) | (uint32_t)slot);
	}
	if (!acquireSfxChannels(v)) return -1;
	++g_sfxStats.immediate;
	startVoice(v, c, vol, pan, pitch);
	return (int)((v.gen << 8) | (uint32_t)slot);
}

static void applyLp(Voice &v) { for (int i = 0; i < v.nch; i++) { if (v.lp > 0.f) { ndspChnIirMonoSetParamsLowPassFilter(v.ch[i], v.lp); ndspChnIirMonoSetEnable(v.ch[i], true); } else ndspChnIirMonoSetEnable(v.ch[i], false); } }
static void startVoice(Voice &v, CacheEnt *c, float vol, float pan, float pitch) { // the DSP side of plat_snd_start
	v.splitLoop = false;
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
		v.wb[i].nsamples = v.intro ? INTRO_SAMPLES : s.samples;
		v.wb[i].looping = !v.intro && (s.flags & 1);
		v.wb[i].adpcm_data = &v.ad[i];
		v.wb[i].status = NDSP_WBUF_DONE;
	}
	applyMix(v, vol, pan); if (v.lp > 0.f) applyLp(v);
	for (int i = 0; i < v.nch; i++) ndspChnWaveBufAdd(v.ch[i], &v.wb[i]);
	if (v.paused) for (int i = 0; i < v.nch; i++) ndspChnSetPaused(v.ch[i], true);
}

// Continue ADPCM from the intro without resetting its decoder state.
// Subsequent iterations use the original full loop and its initial state.
static void queueAmbienceTail(Voice &v, CacheEnt *c) {
	const auto &s = g_snd[v.snd];
	v.intro = false;
	for (int i = 0; i < v.nch; ++i) if (v.wb[i].status == NDSP_WBUF_DONE) {
		++g_sfxStats.late;
		incidents[incidentCount++ % 512] = {v.request, perfScene(), v.snd, 0, 0, 0, "late_tail"};
		startVoice(v, c, v.pvol, v.ppan, v.ppitch);
		return;
	}
	for (int i = 0; i < v.nch; ++i) {
		v.splitLoop = true;
		auto &tail = v.tail[i];
		tail = {};
		tail.data_adpcm = v.wb[i].data_adpcm + INTRO_BYTES;
		tail.nsamples = s.samples - INTRO_SAMPLES;
		tail.status = NDSP_WBUF_DONE;
		auto &loop = v.repeat[i];
		loop = {};
		loop.data_adpcm = v.wb[i].data_adpcm;
		loop.nsamples = s.samples;
		loop.adpcm_data = &v.ad[i];
		loop.looping = true;
		loop.status = NDSP_WBUF_DONE;
		ndspChnWaveBufAdd(v.ch[i], &tail);
		ndspChnWaveBufAdd(v.ch[i], &loop);
	}
}

static Voice *lookup(int id) {
	if (id < 0) return nullptr;
	Voice &v = g_voice[id & 0xFF];
	return (v.used && v.gen == ((uint32_t)id >> 8)) ? &v : nullptr;
}

void plat_snd_voice(int id, float vol, float pan, float pitch) {
	Voice *v = lookup(id); if (!v) return;
	bool pitchChanged = v->ppitch != pitch;
	v->pvol = vol; v->ppan = pan; v->ppitch = pitch;
	if (v->pending) return;
	applyMix(*v, vol, pan);
	if (pitchChanged) for (int i = 0; i < v->nch; i++) ndspChnSetRate(v->ch[i], g_snd[v->snd].rate * pitch);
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
// Main thread only. During map loads, submit ready voices without advancing music or game time.
void plat_snd_pump_ready() {
	if (!g_ok) return;
	for (auto &v : g_voice) {
		if (!v.used || (!v.pending && !v.intro)) continue;
		CacheEnt *c = nullptr; for (auto &e : g_cache) if (e.snd == v.snd) { c = &e; break; }
		if (!c) { v.pending = false; releaseVoice(v); continue; }
		int f = c->flag ? __atomic_load_n(c->flag, __ATOMIC_ACQUIRE) : 0;
		if (f == 2) { v.pending = false; releaseVoice(v); continue; }
		if (v.intro) {
			if (!f) queueAmbienceTail(v, c);
			continue;
		}
		if (f == 1) {
			if (!__atomic_load_n(c->flag + 1, __ATOMIC_ACQUIRE)) continue;
			v.intro = true;
			++g_sfxStats.early;
		}
		if (!acquireSfxChannels(v)) continue;
		u64 now = osGetTime(), readyMs = now > v.pendingAt ? now - v.pendingAt : 0;
		// Acquire above publishes the worker timestamp. Clamp a completion just before pendingAt to zero.
		int32_t wait = (int32_t)((uint32_t)c->flag[2] - (uint32_t)v.pendingAt);
		unsigned io = wait > 0 && (u64)wait <= readyMs ? (unsigned)wait : 0;
		unsigned dispatch = (unsigned)readyMs - io;
		if (io >= 50) ++g_sfxStats.ioSlow;
		if (dispatch >= 50) ++g_sfxStats.dispatchSlow;
		const PerfScene end = perfScene();
		const bool crossed = v.request.loadSerial != end.loadSerial;
		if (v.beginSound) ++g_sfxStats.beginCount;
		else {
			if (readyMs > g_sfxStats.otherMax) {
				g_sfxStats.otherMax = (unsigned)readyMs;
				g_sfxStats.otherSound = v.snd;
			}
			if (!crossed && v.request.map == end.map && v.request.room == end.room &&
			    !strcmp(v.request.phase, "play") && !strcmp(end.phase, "play") && readyMs > g_sfxStats.playMax) {
				g_sfxStats.playMax = (unsigned)readyMs;
				g_sfxStats.playSound = v.snd;
			}
		}
		if (readyMs >= 50) {
			const char *kind = v.beginSound ? "start_button" : crossed ? "cross_load" :
				v.request.map != end.map || v.request.room != end.room ? "room_change" : "wait";
			incidents[incidentCount++ % 512] = {v.request, end, v.snd, (unsigned)readyMs, io, dispatch, kind};
			++g_sfxStats.delayed;
			if (c->size <= (16u << 10)) ++g_sfxStats.shortDelays;
		}
		if (readyMs > g_sfxStats.maxReadyMs) {
			g_sfxStats.maxReadyMs = readyMs;
			g_sfxStats.worstIo = io;
			g_sfxStats.worstDispatch = dispatch;
			g_sfxStats.worstSound = v.snd;
			g_sfxStats.worstBytes = c->size;
		}
		startVoice(v, c, v.pvol, v.ppan, v.ppitch);
	}
}
void plat_snd_update() {
	if (!g_ok) return;
	updateAudioRoute(false);
	plat_mus_update(1.0f / 60.0f);
	plat_snd_pump_ready();
	warmMovement();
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
		if (v.intro && c && c->flag && __atomic_load_n(c->flag, __ATOMIC_ACQUIRE) == 1) {
			startVoice(v, c, v.pvol, v.ppan, v.ppitch);
			continue;
		}
		v.intro = false;
		if (!c || !(g_snd[v.snd].flags & 1) || (c->flag && __atomic_load_n(c->flag, __ATOMIC_ACQUIRE) != 0)) { releaseVoice(v); continue; }
		startVoice(v, c, v.pvol, v.ppan, v.ppitch);
	}
	plat_mus_resume();
}

#include "platform/audio_music.inc"
