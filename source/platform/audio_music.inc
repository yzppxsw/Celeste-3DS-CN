// audio_music.inc - streamed music for audio_3ds.cpp (included at its end; shares its channel pool).
//
// music.idx / music.pack come from tools/audio/music_pack.py (sdmc:/3ds/celeste3ds/audio/ or romfs:/audio/). A music event is
// a set of synchronised stem tracks (DSP-ADPCM, one mono stream per channel) streamed in 0.5 s chunks from
// the SD card into ndsp wave buffers; per-track gains follow the event's parameters.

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

constexpr int MUSIC_SLOTS = 10;
constexpr int BASE_SLOTS = 5;
// Only the reader thread accesses these windows. One seek covers ~32 s at 32 kHz.
struct HistoryWindow {
	uint32_t first = 0, count = 0;
	int16_t data[64][2];
};
struct MChan { int ch = -1; ndspWaveBuf wb[MUSIC_SLOTS]; ndspAdpcmData ad[MUSIC_SLOTS]; u8 *buf[MUSIC_SLOTS] = {}; };
struct MTrack {
	int stem = -1, nch = 0;
	MChan c[2];
	uint32_t nextChunk = 0;
	int writeSlot = 0, slots = BASE_SLOTS;
	FILE *stream = nullptr;
	bool triedStream = false;
	uint32_t streamChunk = 0;
	HistoryWindow history[2];
	float gain = 0;       // current (smoothed) gain
	float target = 0;
	const MTrk *def = nullptr;
	int primed = 0;       // chunks handed to the DSP (event start: the stems are released together once every track is ready)
};
struct MEvent {
	bool used = false; uint32_t gen = 0;
	int ev = -1;
	std::vector<MTrack> t;
	bool loop = true, paused = false, stopping = false;
	bool starting = false; int startTicks = 0;   // channels held paused until the worker has read the initial chunks of every stem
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
// The worker owns refills. The registry pins a track only during its current
// read. Never hold the lock over SD I/O or wait for a whole event queue.
LightLock g_streamLock;
LightEvent g_streamWake;
Thread g_mthread = nullptr;
MTrack *g_streams[MUSIC_CHANNEL_CAP] = {}, *g_reading = nullptr;
bool g_streamQuit = false;
struct MusicStats {
	unsigned reads = 0, errors = 0, empty = 0, sequential = 0, fallback = 0, slow = 0, timeouts = 0;
	u64 maxReadMs = 0;
} g_musicStats;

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

bool slotFree(const MTrack &t, int slot) {
	for (int c = 0; c < t.nch; c++)
		if (t.c[c].wb[slot].status != NDSP_WBUF_DONE) return false;
	return true;
}

bool hasData(const MTrack &t) {
	for (int i = 0; i < t.slots; i++) if (!slotFree(t, i)) return true;
	return false;
}

// Optional SD overlay. Each file starts with its exact CAM1 stem record,
// followed by [history, samples] for each channel in playback order.
static bool readStream(MTrack &t, const MStem &s, uint32_t k, uint32_t start, uint32_t bytes, int slot) {
	if (!t.triedStream) {
		t.triedStream = true;
		char path[96];
		snprintf(path, sizeof path, "sdmc:/3ds/celeste3ds/audio/streams/%d.mus", t.stem);
		t.stream = fopen(path, "rb");
		if (!t.stream) return false;
		// Read several records through a larger stdio buffer.
		if (!plat_low_power()) setvbuf(t.stream, nullptr, _IOFBF, 64u << 10);
		MStem header;
		if (fread(&header, sizeof header, 1, t.stream) != 1 || memcmp(&header, &s, sizeof s)) return false;
	}
	if (!t.stream) return false;
	if (k != t.streamChunk) {
		long pos = sizeof(MStem) + s.ch * (4u * k + start / 14u * 8u);
		if (fseek(t.stream, pos, SEEK_SET)) return false;
	}
	for (int c = 0; c < t.nch; c++) {
		HistoryWindow &w = t.history[c];
		w.first = k; w.count = 0;
		if (fread(w.data[0], 4, 1, t.stream) != 1 ||
		    fread(t.c[c].buf[slot], 1, bytes, t.stream) != bytes) return false;
	}
	// A stereo stem folded down to one DSP channel skips its second half.
	if (t.nch < s.ch && fseek(t.stream, 4 + bytes, SEEK_CUR)) return false;
	t.streamChunk = k + 1;
	return true;
}

// Called under g_streamLock. Only the reader touches history and sample
// bytes in a free slot. Resume and teardown serialize with DSP submission.
bool refill(MTrack &t) {
	const int slot = t.writeSlot;
	uint32_t k, samples, start;
	if (!slotFree(t, slot) || !chunkPlan(t, k, samples, start)) return false;
	const MStem &s = g_mstem[t.stem];
	const uint32_t bytes = ((samples + 13) / 14) * 8;
	g_reading = &t;
	LightLock_Unlock(&g_streamLock);
	const u64 begin = osGetTime();
	const bool streamed = readStream(t, s, k, start, bytes, slot);
	if (!streamed && t.stream) {
		fclose(t.stream); t.stream = nullptr;
		g_musicStats.fallback++;
	}
	if (streamed) g_musicStats.sequential++;
	bool ok = true;
	for (int c = 0; c < t.nch; c++) {
		u8 *buf = t.c[c].buf[slot];
		if (streamed) { DSP_FlushDataCache(buf, bytes); continue; }
		long off = (long)(s.off + (uint32_t)c * s.stride + (start / 14) * 8);
		if (fseek(g_mpack, off, SEEK_SET) || fread(buf, 1, bytes, g_mpack) != bytes) { ok = false; break; }
		DSP_FlushDataCache(buf, bytes);
		HistoryWindow &w = t.history[c];
		if (k < w.first || k - w.first >= w.count) {
			const uint32_t n = s.nChunks - k < 64 ? s.nChunks - k : 64;
			w.count = 0;
			long pos = (long)(s.seekOff + ((uint32_t)c * s.nChunks + k) * 4);
			if (fseek(g_mpack, pos, SEEK_SET) || fread(w.data, 4, n, g_mpack) != n) { ok = false; break; }
			w.first = k; w.count = n;
		}
	}
	const u64 end = osGetTime();
	LightLock_Lock(&g_streamLock);
	g_reading = nullptr;
	g_musicStats.reads++;
	if (end > begin + 250) g_musicStats.slow++;
	if (end > begin && end - begin > g_musicStats.maxReadMs) g_musicStats.maxReadMs = end - begin;
	if (!ok) { g_musicStats.errors++; clearerr(g_mpack); return false; } // retry the same chunk
	if (t.primed && !hasData(t)) g_musicStats.empty++;
	for (int c = 0; c < t.nch; c++) {
		MChan &mc = t.c[c];
		const HistoryWindow &w = t.history[c];
		const int16_t *hist = w.data[k - w.first];
		mc.ad[slot].index = mc.buf[slot][0]; mc.ad[slot].history0 = hist[0]; mc.ad[slot].history1 = hist[1];
		memset(&mc.wb[slot], 0, sizeof mc.wb[slot]);
		mc.wb[slot].data_adpcm = mc.buf[slot];
		mc.wb[slot].nsamples = samples;
		mc.wb[slot].adpcm_data = &mc.ad[slot];
		mc.wb[slot].status = NDSP_WBUF_DONE;
	}
	for (int c = 0; c < t.nch; c++) ndspChnWaveBufAdd(t.c[c].ch, &t.c[c].wb[slot]);
	t.primed++;
	t.nextChunk = k + 1;
	t.writeSlot = (slot + 1) % t.slots;
	return true;
}

void musWorker(void *) {
	for (;;) {
		LightLock_Lock(&g_streamLock);
		if (g_streamQuit) { LightLock_Unlock(&g_streamLock); return; }
		bool progress = false, active = false;
		// One block per stem per round, even when a new event is priming.
		for (auto *track : g_streams) if (track) {
			active = true;
			if (refill(*track)) progress = true;
		}
		LightLock_Unlock(&g_streamLock);
		if (!active) LightEvent_Wait(&g_streamWake);
		else if (!progress) LightEvent_WaitTimeout(&g_streamWake, 12000000);
	}
}

void freeEvent(MEvent &e) {
	LightLock_Lock(&g_streamLock);
	for (auto &t : e.t) for (auto &track : g_streams) if (track == &t) track = nullptr;
	for (auto &t : e.t) while (g_reading == &t) {
		LightLock_Unlock(&g_streamLock);
		svcSleepThread(1000000);
		LightLock_Lock(&g_streamLock);
	}
	LightLock_Unlock(&g_streamLock);
	for (auto &t : e.t) if (t.stream) fclose(t.stream);
	for (auto &t : e.t) for (int c = 0; c < t.nch; c++) {
		MChan &mc = t.c[c];
		if (mc.ch >= 0) { ndspChnWaveBufClear(mc.ch); g_chBusy[mc.ch] = false; }
		for (auto *buf : mc.buf) if (buf) linearFree(buf);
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
			LightLock_Init(&g_streamLock); LightEvent_Init(&g_streamWake, RESET_ONESHOT);
			g_streamQuit = false; g_musicStats = {};
			s32 prio = 0x30; svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
			// Run ahead of page decoding and save writes.
			g_mthread = audioWorker(musWorker, 16 * 1024, prio > 0x18 ? prio - 1 : prio);
			plat_log("audio: music from %s (%s)\n", dir, g_mthread ? "streamed on a worker thread" : "worker thread FAILED, main thread reads");
			return true;
		}
	}
	return false;
}

void plat_mus_exit() {
	for (auto &e : g_mevent) if (e.used) freeEvent(e);
	if (g_mthread) {
		LightLock_Lock(&g_streamLock); g_streamQuit = true; LightLock_Unlock(&g_streamLock);
		LightEvent_Signal(&g_streamWake); threadJoin(g_mthread, U64_MAX); threadFree(g_mthread); g_mthread = nullptr;
	}
	if (FILE *f = fopen(AUDIO_LOG, "w")) {
		writePerfHeader(f);
		if (g_mpack) {
			fprintf(f, "reads=%u errors=%u empty_before_refill=%u sequential=%u fallback=%u max_read_ms=%llu slow_250ms=%u prime_timeouts=%u\n",
				g_musicStats.reads, g_musicStats.errors, g_musicStats.empty, g_musicStats.sequential, g_musicStats.fallback, (unsigned long long)g_musicStats.maxReadMs, g_musicStats.slow, g_musicStats.timeouts);
		} else fprintf(f, "music_pack=0\n");
		fclose(f);
	}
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
	if (slot < 0) {
		for (int i = 0; i < 4; ++i) if (g_mevent[i].stopping) {
			freeEvent(g_mevent[i]); slot = i; break;
		}
		if (slot < 0) return -1;
	}
	MEvent &e = g_mevent[slot];
	const MEv &d = g_mev[ev];
	e.ev = ev; e.vol = vol; e.fade = 1; e.fadeRate = 0; e.paused = e.stopping = e.starting = false; e.loop = d.flags & 1;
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
	// A fading event can otherwise prevent its replacement from starting.
	int available = 0;
	for (int ch = 0; ch < MUSIC_CHANNEL_CAP; ++ch) if (!g_chBusy[ch]) ++available;
	for (auto &old : g_mevent) if (old.used && old.stopping && available < chNeed) {
		for (auto &t : old.t) available += t.nch;
		freeEvent(old);
	}
	if (available < d.nTracks) return -1;
	int monoStems = 0;
	while (chNeed > available) {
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
			for (int i = 0; i < BASE_SLOTS; i++) {
				mc.buf[i] = (u8 *)linearAlloc(CHUNK_BYTES);
				if (!mc.buf[i] && cacheTrimIdle()) mc.buf[i] = (u8 *)linearAlloc(CHUNK_BYTES);
				if (!mc.buf[i]) { ok = false; break; }
			}
			if (!ok) break;
			ndspChnReset(mc.ch);
			ndspChnSetInterp(mc.ch, outputInterp());
			ndspChnSetRate(mc.ch, (float)s.rate);
			ndspChnSetFormat(mc.ch, NDSP_FORMAT_MONO_ADPCM);
			ndspChnSetAdpcmCoefs(mc.ch, (u16 *)s.coefs[c]);
			ndspChnSetPaused(mc.ch, true);   // released together below so the stems start in the same DSP frame
		}
	}
	if (!ok) { e.used = true; freeEvent(e); return -1; }
	// Allocate optional depth only after every channel has its minimum.
	if (g_mthread && !plat_low_power()) for (auto &t : e.t) {
		while (t.slots < MUSIC_SLOTS && linearSpaceFree() > (6u << 20) + t.nch * CHUNK_BYTES) {
			int c = 0;
			for (; c < t.nch; c++)
				if (!(t.c[c].buf[t.slots] = (u8 *)linearAlloc(CHUNK_BYTES))) break;
			if (c != t.nch) break; // freeEvent owns any partial slot
			t.slots++;
		}
	}
	for (auto &t : e.t) {
		t.target = trackTarget(e, t); t.gain = t.target;
		setTrackMix(t, t.gain);
		t.primed = 0;
	}
	LightLock_Lock(&g_streamLock);
	for (auto &t : e.t) {
		for (int c = 0; c < t.nch; c++) for (auto &wb : t.c[c].wb) wb.status = NDSP_WBUF_DONE;
		// Every registered stem owns at least one of MUSIC_CHANNEL_CAP channels.
		if (g_mthread) for (auto &track : g_streams) if (!track) { track = &t; break; }
	}
	if (!g_mthread) for (int sl = 0; sl < BASE_SLOTS; sl++) for (auto &t : e.t) refill(t);
	LightLock_Unlock(&g_streamLock);
	if (g_mthread) LightEvent_Signal(&g_streamWake);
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
bool plat_mus_active(int id) { MEvent *e = mlookup(id); return e != nullptr; }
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
		LightLock_Lock(&g_streamLock);
		bool anyAlive = false;
		for (auto &t : e.t) {
			t.target = trackTarget(e, t);
			float k = GAIN_SLEW * dt; if (k > 1) k = 1;
			float before = t.gain;
			t.gain += (t.target - t.gain) * k;
			if (fabsf(t.gain - before) > 1e-4f) setTrackMix(t, t.gain);
			if (e.paused && !e.starting) { anyAlive = true; continue; }
			if (!g_mthread) refill(t);
			const MStem &stem = g_mstem[t.stem];
			if (hasData(t) || t.nextChunk < stem.nChunks || (stem.flags & 1)) anyAlive = true;
		}
		if (e.starting) { // Keep short one-shots responsive and start all stems together.
			bool ready = ++e.startTicks > 120;
			if (ready) g_musicStats.timeouts++;
			if (!ready) {
				ready = true;
				for (auto &t : e.t) {
					int needed = t.slots > BASE_SLOTS ? 4 : 2;
					const auto &s = g_mstem[t.stem];
					if (t.primed < needed && ((s.flags & 1) || t.nextChunk < s.nChunks)) ready = false;
				}
			}
			if (ready) { e.starting = false; if (!e.paused) for (auto &t : e.t) for (int c = 0; c < t.nch; c++) ndspChnSetPaused(t.c[c].ch, false); }
			anyAlive = true;
		}
		LightLock_Unlock(&g_streamLock);
		if (!anyAlive) freeEvent(e); // release completed one-shots even after the game drops their handles
	}
}

// Re-submit resident chunks in playback order. A read in flight owns only
// the free write slot and will submit it after we release the stream lock.
void plat_mus_resume() {
	if (!g_mpack) return;
	LightLock_Lock(&g_streamLock);
	for (auto &e : g_mevent) {
		if (!e.used) continue;
		e.starting = true; e.startTicks = 0;
		for (auto &t : e.t) {
			const MStem &s = g_mstem[t.stem];
			int queued[MUSIC_SLOTS];
			t.primed = 0;
			for (int i = 0; i < t.slots; ++i) {
				int slot = (t.writeSlot + i) % t.slots;
				if (!slotFree(t, slot)) queued[t.primed++] = slot;
			}
			for (int c = 0; c < t.nch; c++) {
				MChan &mc = t.c[c];
				ndspChnWaveBufClear(mc.ch);
				ndspChnReset(mc.ch);
				ndspChnSetInterp(mc.ch, outputInterp());
				ndspChnSetRate(mc.ch, (float)s.rate);
				ndspChnSetFormat(mc.ch, NDSP_FORMAT_MONO_ADPCM);
				ndspChnSetAdpcmCoefs(mc.ch, (u16 *)s.coefs[c]);
				ndspChnSetPaused(mc.ch, true);
				for (auto &wb : mc.wb) wb.status = NDSP_WBUF_DONE;
				for (int i = 0; i < t.primed; ++i) {
					auto &wb = mc.wb[queued[i]];
					ndspChnWaveBufAdd(mc.ch, &wb);
				}
			}
			setTrackMix(t, t.gain);
		}
	}
	LightLock_Unlock(&g_streamLock);
	if (g_mthread) LightEvent_Signal(&g_streamWake);
}
