// audio_music.inc - streamed music for audio_3ds.cpp (included at its end; shares its channel pool).
//
// music.idx / music.pack come from tools/audio/music_pack.py (sdmc:/3ds/celeste3ds/audio/ or romfs:/audio/). A music event is
// a set of synchronised stem tracks (DSP-ADPCM, one mono stream per channel) streamed in 0.5 s chunks from
// the SD card into double-buffered ndsp wave buffers; per-track gains follow the event's parameters.

namespace {

#pragma pack(push, 1)
struct MStem { uint32_t off, frames, loopStart, loopEnd, stride, seekOff, nChunks; uint16_t rate; uint8_t ch, flags; int16_t coefs[2][16]; };
struct MEv { uint32_t hash, firstTrack; uint16_t nTracks, flags; uint32_t lengthMs; };
struct MGate { uint32_t hash, n; float def, pad; float v[8], m[8]; };       // multiplier m(p): piecewise linear over the stops, clamped outside
struct MTrk { uint32_t stem; int32_t startFrames; float base; uint32_t nGates; MGate gate[2]; };
#pragma pack(pop)
static_assert(sizeof(MStem) == 96 && sizeof(MEv) == 16 && sizeof(MTrk) == 176, "music.idx records");

constexpr uint32_t CHUNK_FRAMES = 1168;                    // 14-sample ADPCM frames per chunk
constexpr uint32_t CHUNK_SAMPLES = CHUNK_FRAMES * 14;      // 16352 samples = 0.511 s at 32 kHz
constexpr uint32_t CHUNK_BYTES = CHUNK_FRAMES * 8;
constexpr float MUSIC_FADE_OUT = 1.0f;                      // seconds; the events' real release times are not in the renders
constexpr float GAIN_SLEW = 4.0f;                           // 1/s: param-driven gain changes settle in ~0.25 s
constexpr uint32_t HASH_FADE = 0xf16d8413u;                 // fnv1a("fade") - checked by the host at init

std::vector<MStem> g_mstem;
std::vector<MEv> g_mev;
std::vector<MTrk> g_mtrk;
FILE *g_mpack = nullptr;
FILE *g_mpackW = nullptr;    // the worker thread's own handle (a FILE is not shared between threads)
char g_mpackPath[112];

// Refill reads (an fseek + fread per channel and chunk, against the romfs/SD file) block on the FS service: a layered
// music event queues a burst of them every 0.5 s, which stalled the frame. They run on a worker thread instead.
struct MJob {
	volatile int state = 0;                      // 0 idle, 1 queued/running, 2 done, 3 failed
	int nch = 0; uint32_t seq = 0, k = 0, samples = 0, bytes = 0;
	u8 *buf[2] = {nullptr, nullptr};
	long off[2] = {0, 0}, histOff[2] = {0, 0};
	int16_t hist[2][2] = {{0, 0}, {0, 0}};
};

struct MChan { int ch = -1; ndspWaveBuf wb[2]; ndspAdpcmData ad[2]; u8 *buf[2] = {nullptr, nullptr}; };
struct MTrack {
	int stem = -1, nch = 0;
	MChan c[2];
	uint32_t nextChunk = 0;
	MJob job[2];
	float gain = 0;       // current (smoothed) gain
	float target = 0;
	const MTrk *def = nullptr;
	int primed = 0;       // chunks handed to the DSP (event start: the stems are released together once every track has both)
};
struct MEvent {
	bool used = false; uint32_t gen = 0;
	int ev = -1;
	std::vector<MTrack> t;
	bool loop = true, paused = false, stopping = false, ended = false;
	bool starting = false; int startTicks = 0;   // channels held paused until the worker has read the first two chunks of every stem
	float vol = 1, fade = 1, fadeRate = 0;
	int np = 0; uint32_t ph[6]; float pv[6];
};
MEvent g_mevent[4];

float paramValue(const MEvent &e, uint32_t h, float dflt) {
	for (int i = 0; i < e.np; i++) if (e.ph[i] == h) return e.pv[i];
	return dflt;
}

// A stem is [intro][loop]: the intro (loopStart samples, a multiple of 14) is chunked from sample 0, the
// loop section is chunked from loopStart, so a loop restart always begins on a chunk boundary whose decoder
// history is in the seek table. Non-looping stems have loopStart 0 and end after the last chunk.
LightSemaphore g_jobSem; LightLock g_jobLock;
MJob *g_jobq[64]; uint32_t g_jobHead = 0, g_jobTail = 0, g_jobSeq = 0;
volatile bool g_jobQuit = false; Thread g_mthread = nullptr;

void musWorker(void *) {
	for (;;) {
		LightSemaphore_Acquire(&g_jobSem, 1);
		if (g_jobQuit) break;
		LightLock_Lock(&g_jobLock); MJob *j = g_jobq[g_jobHead++ & 63]; LightLock_Unlock(&g_jobLock);
		bool ok = g_mpackW != nullptr;
		for (int c = 0; c < j->nch && ok; c++) {
			ok = fseek(g_mpackW, j->off[c], SEEK_SET) == 0 && fread(j->buf[c], 1, j->bytes, g_mpackW) == j->bytes;
			if (ok) ok = fseek(g_mpackW, j->histOff[c], SEEK_SET) == 0 && fread(j->hist[c], 2, 2, g_mpackW) == 2;
		}
		j->state = ok ? 2 : 3;
	}
}

// a chunk's position in the stem; false: a one-shot stem ended
bool chunkPlan(MTrack &t, uint32_t &k, uint32_t &samples, uint32_t &start) {
	const MStem &s = g_mstem[t.stem];
	uint32_t nIntro = (s.loopStart + CHUNK_SAMPLES - 1) / CHUNK_SAMPLES;
	if (t.nextChunk >= s.nChunks) {
		if (!(s.flags & 1)) return false;
		t.nextChunk = nIntro;
	}
	k = t.nextChunk;
	if (k < nIntro) { start = k * CHUNK_SAMPLES; samples = s.loopStart - start; }
	else { start = s.loopStart + (k - nIntro) * CHUNK_SAMPLES; samples = s.frames - start; }
	if (samples > CHUNK_SAMPLES) samples = CHUNK_SAMPLES;
	return true;
}

void queueChunk(MTrack &t, int slot) {
	uint32_t k, samples, start;
	if (!chunkPlan(t, k, samples, start)) return;
	const MStem &s = g_mstem[t.stem];
	MJob &j = t.job[slot];
	j.nch = t.nch; j.k = k; j.samples = samples; j.bytes = ((samples + 13) / 14) * 8;
	for (int c = 0; c < t.nch; c++) {
		j.buf[c] = t.c[c].buf[slot];
		j.off[c] = (long)(s.off + (uint32_t)c * s.stride + (start / 14) * 8);
		j.histOff[c] = (long)(s.seekOff + ((uint32_t)c * s.nChunks + k) * 4);
	}
	t.nextChunk = k + 1;
	j.seq = ++g_jobSeq; j.state = 1;
	LightLock_Lock(&g_jobLock); g_jobq[g_jobTail++ & 63] = &j; LightLock_Unlock(&g_jobLock);
	LightSemaphore_Release(&g_jobSem, 1);
}

void finishChunk(MTrack &t, int slot) {
	MJob &j = t.job[slot];
	for (int c = 0; c < t.nch; c++) {
		MChan &mc = t.c[c];
		DSP_FlushDataCache(mc.buf[slot], j.bytes);
		mc.ad[slot].index = mc.buf[slot][0]; mc.ad[slot].history0 = j.hist[c][0]; mc.ad[slot].history1 = j.hist[c][1];
		memset(&mc.wb[slot], 0, sizeof mc.wb[slot]);
		mc.wb[slot].data_adpcm = mc.buf[slot];
		mc.wb[slot].nsamples = j.samples;
		mc.wb[slot].adpcm_data = &mc.ad[slot];
		mc.wb[slot].status = NDSP_WBUF_DONE;
	}
	for (int c = 0; c < t.nch; c++) ndspChnWaveBufAdd(t.c[c].ch, &t.c[c].wb[slot]);
	t.primed++;
}

bool fillChunk(MTrack &t, int slot) { // synchronous (event start: the stems must have data before they are released)
	const MStem &s = g_mstem[t.stem];
	uint32_t nIntro = (s.loopStart + CHUNK_SAMPLES - 1) / CHUNK_SAMPLES;
	if (t.nextChunk >= s.nChunks) {
		if (!(s.flags & 1)) return false;   // one-shot stem ended
		t.nextChunk = nIntro;
	}
	uint32_t k = t.nextChunk;
	uint32_t start, samples;
	if (k < nIntro) { start = k * CHUNK_SAMPLES; samples = s.loopStart - start; }
	else { start = s.loopStart + (k - nIntro) * CHUNK_SAMPLES; samples = s.frames - start; }
	if (samples > CHUNK_SAMPLES) samples = CHUNK_SAMPLES;
	uint32_t bytes = ((samples + 13) / 14) * 8;
	for (int c = 0; c < t.nch; c++) {
		MChan &mc = t.c[c];
		fseek(g_mpack, (long)(s.off + (uint32_t)c * s.stride + (start / 14) * 8), SEEK_SET);
		if (fread(mc.buf[slot], 1, bytes, g_mpack) != bytes) return false;
		DSP_FlushDataCache(mc.buf[slot], bytes);
		int16_t hist[2] = {0, 0};
		fseek(g_mpack, (long)(s.seekOff + ((uint32_t)c * s.nChunks + k) * 4), SEEK_SET);
		if (fread(hist, 2, 2, g_mpack) != 2) return false;
		mc.ad[slot].index = mc.buf[slot][0]; mc.ad[slot].history0 = hist[0]; mc.ad[slot].history1 = hist[1];
		memset(&mc.wb[slot], 0, sizeof mc.wb[slot]);
		mc.wb[slot].data_adpcm = mc.buf[slot];
		mc.wb[slot].nsamples = samples;
		mc.wb[slot].adpcm_data = &mc.ad[slot];
		mc.wb[slot].status = NDSP_WBUF_DONE;
	}
	for (int c = 0; c < t.nch; c++) ndspChnWaveBufAdd(t.c[c].ch, &t.c[c].wb[slot]);
	t.nextChunk = k + 1;
	return true;
}

void freeEvent(MEvent &e) {
	for (auto &t : e.t) for (int sl = 0; sl < 2; sl++) while (t.job[sl].state == 1) svcSleepThread(1000000);
	for (auto &t : e.t) for (int c = 0; c < t.nch; c++) {
		MChan &mc = t.c[c];
		if (mc.ch >= 0) { ndspChnWaveBufClear(mc.ch); g_chBusy[mc.ch] = false; }
		if (mc.buf[0]) linearFree(mc.buf[0]);
		if (mc.buf[1]) linearFree(mc.buf[1]);
	}
	e.t.clear(); e.used = false; e.gen++;
}

void setTrackMix(MTrack &t, float g) {
	for (int c = 0; c < t.nch; c++) {
		float mix[12] = {0};
		if (t.nch == 1) mix[0] = mix[1] = g; else mix[c] = g;
		ndspChnSetMix(t.c[c].ch, mix);
	}
}

float gateMult(const MGate &g, float p) {
	if (g.n == 0) return 1.0f;
	if (p <= g.v[0]) return g.m[0];
	for (uint32_t i = 1; i < g.n; i++)
		if (p <= g.v[i]) {
			float u = g.v[i] != g.v[i - 1] ? (p - g.v[i - 1]) / (g.v[i] - g.v[i - 1]) : 1.0f;
			return g.m[i - 1] + (g.m[i] - g.m[i - 1]) * u;
		}
	return g.m[g.n - 1];
}

float trackTarget(const MEvent &e, const MTrack &t) {
	const MTrk &d = *t.def;
	float g = d.base;
	for (uint32_t i = 0; i < d.nGates && i < 2; i++) g *= gateMult(d.gate[i], paramValue(e, d.gate[i].hash, d.gate[i].def));
	return g * e.vol * e.fade * paramValue(e, HASH_FADE, 1.0f) * g_musVol;
}

MEvent *mlookup(int id) {
	if (id < 0) return nullptr;
	MEvent &e = g_mevent[id & 3];
	return (e.used && e.gen == ((uint32_t)id >> 8)) ? &e : nullptr;
}

} // namespace

bool plat_mus_init() {
	if (g_mpack) return true;
	// sdmc:/3ds/celeste3ds/audio/ wins (swap music without reinstalling), else the copy inside the CIA's romfs
	static const char *dirs[] = {
#ifdef CELESTE_REMOTE
		"sdmc:/3ds/hwtest/celeste/assets/audio/",
#endif
		"sdmc:/3ds/celeste3ds/audio/", "romfs:/audio/"};
	for (const char *dir : dirs) {
		char path[96]; snprintf(path, sizeof path, "%smusic.idx", dir);
		FILE *f = fopen(path, "rb");
		if (!f) continue;
		char magic[4]; uint32_t ns = 0, ne = 0, nt = 0;
		if (fread(magic, 1, 4, f) != 4 || memcmp(magic, "CAM1", 4) || fread(&ns, 4, 1, f) != 1 || fread(&ne, 4, 1, f) != 1 || fread(&nt, 4, 1, f) != 1) { fclose(f); continue; }
		g_mstem.resize(ns); g_mev.resize(ne); g_mtrk.resize(nt);
		bool ok = fread(g_mstem.data(), sizeof(MStem), ns, f) == ns && fread(g_mev.data(), sizeof(MEv), ne, f) == ne && fread(g_mtrk.data(), sizeof(MTrk), nt, f) == nt;
		fclose(f);
		if (!ok) continue;
		snprintf(path, sizeof path, "%smusic.pack", dir);
		g_mpack = fopen(path, "rb");
		if (g_mpack) {
			snprintf(g_mpackPath, sizeof g_mpackPath, "%s", path);
			g_mpackW = fopen(path, "rb");
			LightSemaphore_Init(&g_jobSem, 0, 64); LightLock_Init(&g_jobLock);
			g_jobQuit = false; g_jobHead = g_jobTail = 0;
			s32 prio = 0x30; svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
			if (g_mpackW) g_mthread = audioWorker(musWorker, 16 * 1024, prio + 1 > 0x3F ? 0x3F : prio + 1);
			plat_log("audio: music from %s (%s)\n", dir, g_mthread ? "streamed on a worker thread" : "worker thread FAILED, main thread reads");
			return true;
		}
	}
	return false;
}

void plat_mus_exit() {
	for (auto &e : g_mevent) if (e.used) freeEvent(e);
	if (g_mthread) { g_jobQuit = true; LightSemaphore_Release(&g_jobSem, 1); threadJoin(g_mthread, U64_MAX); threadFree(g_mthread); g_mthread = nullptr; }
	if (g_mpackW) { fclose(g_mpackW); g_mpackW = nullptr; }
	if (g_mpack) { fclose(g_mpack); g_mpack = nullptr; }
}

int plat_mus_find(const char *path) {
	if (!g_mpack || !path) return -1;
	uint32_t h = fnv1a(path);
	for (size_t i = 0; i < g_mev.size(); i++) if (g_mev[i].hash == h) return (int)i;
	return -1;
}

bool plat_mus_info(int ev, bool *loop) {
	if (ev < 0 || ev >= (int)g_mev.size()) return false;
	if (loop) *loop = g_mev[ev].flags & 1;
	return true;
}

int plat_mus_start(int ev, float vol, const uint32_t *phash, const float *pval, int np) {
	if (!g_ok || !g_mpack || ev < 0 || ev >= (int)g_mev.size()) return -1;
	int slot = -1;
	for (int i = 0; i < 4; i++) if (!g_mevent[i].used) { slot = i; break; }
	if (slot < 0) return -1;
	MEvent &e = g_mevent[slot];
	const MEv &d = g_mev[ev];
	e.ev = ev; e.vol = vol; e.fade = 1; e.fadeRate = 0; e.paused = e.stopping = e.ended = e.starting = false; e.loop = d.flags & 1;
	e.np = 0;
	for (int i = 0; i < np && i < 6; i++) { e.ph[e.np] = phash[i]; e.pv[e.np] = pval[i]; e.np++; }
	e.t.clear(); e.t.resize(d.nTracks);
	// The 24 DSP channels are shared with SFX. Very layered events (Mirror Temple's
	// mirror theme: 12 stereo stems, Farewell cassette rooms: 13) used to take all
	// channels or fail outright. Cap music at MUSIC_CHANNEL_CAP; if the event still
	// needs more, collapse the least important stereo stems to a centred mono channel.
	int chNeed = 0;
	for (int k = 0; k < d.nTracks; k++) {
		MTrack &t = e.t[k];
		t.def = &g_mtrk[d.firstTrack + k]; t.stem = (int)t.def->stem;
		t.nch = g_mstem[t.stem].ch;
		t.target = trackTarget(e, t);
		chNeed += t.nch;
	}
	int monoStems = 0;
	while (chNeed > MUSIC_CHANNEL_CAP) {
		int pick = -1; bool pickSilent = false; float pickBase = 0.f;
		for (int k = 0; k < d.nTracks; k++) {
			MTrack &t = e.t[k];
			if (g_mstem[t.stem].ch != 2 || t.nch != 2) continue;
			const bool silent = t.target <= 1e-4f;
			if (pick < 0 || (silent && !pickSilent) || (silent == pickSilent && t.def->base < pickBase)) {
				pick = k; pickSilent = silent; pickBase = t.def->base;
			}
		}
		if (pick < 0) break;
		e.t[pick].nch = 1; chNeed--; monoStems++;
	}
	if (monoStems) plat_log("audio: music %d needs more DSP channels; %d stem(s) centred mono (%d channels)\n", ev, monoStems, chNeed);
	bool ok = true;
	for (int k = 0; k < d.nTracks && ok; k++) {
		MTrack &t = e.t[k];
		const MStem &s = g_mstem[t.stem];
		int chs[2];
		if (!allocChannelsLow(t.nch, chs)) { ok = false; break; }
		for (int c = 0; c < t.nch; c++) {
			MChan &mc = t.c[c];
			mc.ch = chs[c]; g_chBusy[mc.ch] = true;
			mc.buf[0] = (u8 *)linearAlloc(CHUNK_BYTES); mc.buf[1] = (u8 *)linearAlloc(CHUNK_BYTES);
			if (!mc.buf[0] || !mc.buf[1]) { ok = false; break; }
			ndspChnReset(mc.ch);
			ndspChnSetInterp(mc.ch, NDSP_INTERP_LINEAR);
			ndspChnSetRate(mc.ch, (float)s.rate);
			ndspChnSetFormat(mc.ch, NDSP_FORMAT_MONO_ADPCM);
			ndspChnSetAdpcmCoefs(mc.ch, (u16 *)s.coefs[c]);
			ndspChnSetPaused(mc.ch, true);   // released together below so the stems start in the same DSP frame
		}
	}
	if (!ok) { e.used = true; freeEvent(e); return -1; }
	for (auto &t : e.t) {
		t.target = trackTarget(e, t); t.gain = t.target;
		setTrackMix(t, t.gain);
		t.primed = 0;
		if (g_mthread) { // the first two chunks are read by the worker (a synchronous read here stalled the frame: 36.8 ms update on room entry)
			for (int c = 0; c < t.nch; c++) for (int sl = 0; sl < 2; sl++) t.c[c].wb[sl].status = NDSP_WBUF_DONE;
			t.job[0].state = t.job[1].state = 0;
			queueChunk(t, 0); queueChunk(t, 1);
		} else { fillChunk(t, 0); fillChunk(t, 1); }
	}
	e.used = true;
	if (g_mthread) { e.starting = true; e.startTicks = 0; return (int)((e.gen << 8) | (uint32_t)slot); } // plat_mus_update releases the stems together
	for (auto &t : e.t) for (int c = 0; c < t.nch; c++) ndspChnSetPaused(t.c[c].ch, false);
	return (int)((e.gen << 8) | (uint32_t)slot);
}

void plat_mus_params(int id, const uint32_t *phash, const float *pval, int np) {
	MEvent *e = mlookup(id); if (!e) return;
	e->np = 0;
	for (int i = 0; i < np && i < 6; i++) { e->ph[e->np] = phash[i]; e->pv[e->np] = pval[i]; e->np++; }
}
void plat_mus_volume(int id, float v) { MEvent *e = mlookup(id); if (e) e->vol = v; }
void plat_mus_stop(int id, bool fade) {
	MEvent *e = mlookup(id); if (!e) return;
	if (!fade) { freeEvent(*e); return; }
	e->stopping = true; e->fadeRate = 1.0f / MUSIC_FADE_OUT;
}
bool plat_mus_active(int id) { MEvent *e = mlookup(id); return e && !e->ended; }
void plat_mus_pause(int id, bool p) {
	MEvent *e = mlookup(id); if (!e || e->paused == p) return;
	e->paused = p;
	if (e->starting) return; // still held back: plat_mus_update releases it unless paused
	for (auto &t : e->t) for (int c = 0; c < t.nch; c++) ndspChnSetPaused(t.c[c].ch, p);
}

void plat_mus_update(float dt) {
	if (!g_mpack) return;
	for (auto &e : g_mevent) {
		if (!e.used) continue;
		if (e.stopping) { e.fade -= e.fadeRate * dt; if (e.fade <= 0) { freeEvent(e); continue; } }
		bool anyAlive = false;
		for (auto &t : e.t) {
			t.target = trackTarget(e, t);
			float k = GAIN_SLEW * dt; if (k > 1) k = 1;
			float before = t.gain;
			t.gain += (t.target - t.gain) * k;
			if (fabsf(t.gain - before) > 1e-4f) setTrackMix(t, t.gain);
			if (e.paused && !e.starting) { anyAlive = true; continue; }
			for (;;) { // completed reads reach the DSP in the order they were queued
				int pick = -1;
				for (int slot = 0; slot < 2; slot++) if (t.job[slot].state != 0 && (pick < 0 || t.job[slot].seq < t.job[pick].seq)) pick = slot;
				if (pick < 0 || t.job[pick].state == 1) break;
				if (t.job[pick].state == 2) finishChunk(t, pick);
				t.job[pick].state = 0;
			}
			for (int slot = 0; slot < 2; slot++) {
				if (t.job[slot].state != 0) continue;
				bool free_ = true;
				for (int c = 0; c < t.nch; c++) free_ = free_ && (t.c[c].wb[slot].status == NDSP_WBUF_DONE);
				if (!free_) continue;
				if (g_mthread) queueChunk(t, slot); else fillChunk(t, slot);
			}
			for (int slot = 0; slot < 2; slot++) {
				if (t.job[slot].state != 0) anyAlive = true;
				for (int c = 0; c < t.nch; c++) if (t.c[c].wb[slot].status != NDSP_WBUF_DONE) anyAlive = true;
			}
		}
		if (e.starting) { // release every stem in the same DSP frame once each has its first two chunks (or after 0.5 s, if a read failed)
			bool ready = ++e.startTicks > 30;
			if (!ready) { ready = true; for (auto &t : e.t) if (t.primed < 2) ready = false; }
			if (ready) { e.starting = false; if (!e.paused) for (auto &t : e.t) for (int c = 0; c < t.nch; c++) ndspChnSetPaused(t.c[c].ch, false); }
			anyAlive = true;
		}
		if (!anyAlive) e.ended = true;   // one-shot music finished
	}
}

// Wake from sleep: reset and reconfigure every music channel, drop the wave buffers the DSP may have lost, and let plat_mus_update refill both slots.
// The chunks that were queued on the DSP are skipped (the stream continues at nextChunk, which is already past them); every stem skips the same amount.
void plat_mus_resume() {
	for (auto &e : g_mevent) {
		if (!e.used) continue;
		for (auto &t : e.t) {
			const MStem &s = g_mstem[t.stem];
			for (int c = 0; c < t.nch; c++) {
				MChan &mc = t.c[c];
				ndspChnWaveBufClear(mc.ch);
				ndspChnReset(mc.ch);
				ndspChnSetInterp(mc.ch, NDSP_INTERP_LINEAR);
				ndspChnSetRate(mc.ch, (float)s.rate);
				ndspChnSetFormat(mc.ch, NDSP_FORMAT_MONO_ADPCM);
				ndspChnSetAdpcmCoefs(mc.ch, (u16 *)s.coefs[c]);
				ndspChnSetPaused(mc.ch, e.paused || e.starting);
				for (int slot = 0; slot < 2; slot++) if (t.job[slot].state == 0) mc.wb[slot].status = NDSP_WBUF_DONE; // jobs in flight finish and queue as usual
			}
			setTrackMix(t, t.gain);
		}
	}
}
