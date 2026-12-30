// audio.cpp - port of Celeste.Audio / AudioState / AudioTrackState (decompile: Celeste/Audio.cs, AudioState.cs).
//
// FMOD Studio is replaced by pre-rendered events (tools/audio) played through plat_snd_* (OpenDSP/ndsp).
// The class keeps the original entry points and semantics: Play/Loop/Stop/Pause/Resume/Position/
// SetParameter/CreateInstance/IsPlaying, buses and VCAs, snapshots, SetMusic/SetAmbience/SetMusicParam/
// SetAltMusic, AudioState.Apply. What the renders cannot reproduce is listed in ROADMAP.md ("Audio").
#include "game_internal.h"
#ifdef __3DS__
#include "platform/perf_log.h"
#endif
#pragma once

uint32_t audioHash(const char *s) { // matches tools/audio/convert_sfx.py fnv1a
	uint32_t h = 0x811C9DC5u;
	for (; *s; s++) h = (h ^ (uint8_t)*s) * 0x01000193u;
	return h;
}

namespace Audio {
	EventInstance pool[256];
	static int poolCursor = 0;
	static const float *camXp = nullptr, *camYp = nullptr; // Audio.SetCamera: Camera.Position
	EventInstance *currentMusicEvent = nullptr, *currentAltMusicEvent = nullptr, *currentAmbientEvent = nullptr;
	EventInstance *mainDownSnapshot = nullptr, *musicUnderwaterSnapshot = nullptr;
	static EventInstance *dialogSnapshot = nullptr; // Level.DialogSnapshot: snapshot:/dialogue_in_progress
	// Snapshots measured with the real runtime (BankRender BR_SNAPSHOT; renders and fit in tools/fmod/snapshots): a dev-time step, the constants below are baked in
	static EventInstance *pauseSnapshot = nullptr, *dashAssistSnapshot = nullptr, *wingsSnapshot = nullptr, *grannyCloudsSnapshot = nullptr, *speedSnapshot = nullptr; static float speedPitch = 1.f;
	static EventInstance *cafeSnapshot = nullptr; // WaveDashTutorialMachine.snapshot: snapshot:/game_10_inside_cafe
	std::string CurrentMusic;
	static bool musicUnderwater = false, ready = false;
	static bool busPaused[BUS_COUNT] = {};
	static bool busMuted[BUS_COUNT] = {};
	static float vcaMusic = 1, vcaGameplay = 1, vcaUi = 1;
	static const uint8_t *mirrorModeP = nullptr; // SaveData.Instance.Assists.MirrorMode (Audio.Position: the listener-relative x is negated)

	static int busOf(const char *path) {
		if (!strncmp(path, "event:/ui/", 10)) return BUS_UI;
		if (!strncmp(path, "event:/music/stings", 19)) return BUS_STINGS;
		if (!strncmp(path, "event:/music/", 13) || !strncmp(path, "event:/new_content/music/", 25)) return BUS_MUSIC;
		return BUS_GAMEPLAY;
	}
	static float busVca(int bus) { return bus == BUS_MUSIC ? vcaMusic : bus == BUS_UI ? vcaUi : bus == BUS_STINGS ? vcaGameplay : vcaGameplay; }
	static bool eventSnapshotName(const char *p) { return !strncmp(p, "snapshot:/", 10); }

	static EventInstance *allocInstance() {
		for (int n = 0; n < 256; n++) {
			EventInstance &e = pool[(poolCursor + n) & 255];
			if (!e.inUse) { poolCursor = (poolCursor + n + 1) & 255; e = EventInstance(); e.inUse = true; return &e; }
		}
		return nullptr;
	}

	// Scheduled sounds (coroutine delays of the original, e.g. CrumblePlatform.TileIn): played once their delay has run down
		Delayed delayed[32];
	void Init() { ready = plat_snd_init(); }
	void Unload() { if (ready) plat_snd_exit(); ready = false; }
	void SetCamera(const float *x, const float *y) { camXp = x; camYp = y; }
	void SetMirrorFlag(const uint8_t *p) { mirrorModeP = p; }

	static void applyVoice(EventInstance *e) {
		if (e->voice < 0) return;
		float v = e->vol * e->gain3d * busVca(e->bus) * (busMuted[e->bus] ? 0.0f : 1.0f);
		if (e == currentMusicEvent && mainDownSnapshot && mainDownSnapshot->state == PB_PLAYING) v = 0; // snapshot:/music_mains_mute
		// snapshot:/dialogue_in_progress: measured with the real runtime (BankRender BR_SNAPSHOT): -6 dB (x0.5) on the music, gameplay sfx and ambience buses; the ui bus and the voices themselves are untouched
		if (dialogSnapshot && dialogSnapshot->state == PB_PLAYING && (e->bus == BUS_MUSIC || e->bus == BUS_GAMEPLAY) && strncmp(e->name, "event:/char/dialogue/", 21)) v *= 0.5f;
		// snapshot:/game_10_inside_cafe: measured with the real runtime (BankRender BR_SNAPSHOT, tools/fmod; renders in audio_render/snapshot_measure): music, gameplay sfx and ui unchanged; the env events
		// (event:/env/*, event:/new_content/env/*) get a 1-pole low-pass (first-order fit of event:/new_content/env/local/kevinpc and event:/new_content/env/10_voidspiral: 570 / 490 Hz, residual 3.8 / 20.7 dB^2,
		// the mean is used) and event:/new_content/env/local/cafe_sign is 20 dB down (flat) -- the sign is also stopped by the machine while the player is inside.
		float lpHz = 0.f, pitchMul = 1.f;
		if (cafeSnapshot && cafeSnapshot->state == PB_PLAYING && (!strncmp(e->name, "event:/env/", 11) || !strncmp(e->name, "event:/new_content/env/", 23))) {
			if (!strcmp(e->name, "event:/new_content/env/local/cafe_sign")) v *= 0.1f; else lpHz = 530.f;
		}
		{ // snapshot:/pause_menu: music x0.291 (-10.7 dB), nothing else; snapshot:/game_gen_dash_assist_active: gameplay sfx x0.036 (-29 dB), env events x0.887
			const bool env = !strncmp(e->name, "event:/env/", 11) || !strncmp(e->name, "event:/new_content/env/", 23);
			if (pauseSnapshot && pauseSnapshot->state == PB_PLAYING && e->bus == BUS_MUSIC) v *= 0.291f;
			if (dashAssistSnapshot && dashAssistSnapshot->state == PB_PLAYING && e->bus == BUS_GAMEPLAY) v *= env ? 0.887f : 0.036f;
			// snapshot:/game_10_bird_wings_silenced: event:/new_content/env/10_rain x0.224, 10_rushingvoid x0.766; snapshot:/game_10_granny_clouds_dialogue: 10_rain x0.272, 10_rushingvoid x0.833 (other probed events unchanged)
			const bool rain = !strcmp(e->name, "event:/new_content/env/10_rain"), rush = !strcmp(e->name, "event:/new_content/env/10_rushingvoid");
			if (wingsSnapshot && wingsSnapshot->state == PB_PLAYING) { if (rain) v *= 0.224f; else if (rush) v *= 0.766f; }
			if (grannyCloudsSnapshot && grannyCloudsSnapshot->state == PB_PLAYING) { if (rain) v *= 0.272f; else if (rush) v *= 0.833f; }
			if (speedSnapshot && speedSnapshot->state == PB_PLAYING && e->mus < 0 && (env || e->bus == BUS_GAMEPLAY)) pitchMul = speedPitch; // assist_game_speed / variant_speed: pitch of gameplay sfx and ambience
		}
		if (e->mus < 0) plat_snd_lowpass(e->voice, lpHz);
		if (e->mus >= 0) {
			plat_mus_volume(e->voice, v);
			plat_mus_pause(e->voice, e->paused || busPaused[e->bus]);
			return;
		}
		plat_snd_voice(e->voice, v, e->pan3d, e->pitch * pitchMul);
		plat_snd_pause(e->voice, e->paused || busPaused[e->bus]);
	}
	static bool voiceActive(EventInstance *e) { return e->mus >= 0 ? plat_mus_active(e->voice) : plat_snd_active(e->voice); }

	// EventInstance.start(): snapshots just become "running"; events begin a voice
	void start(EventInstance *e) {
		if (!e) return;
		if (e->snapshot) { e->state = PB_PLAYING; return; }
		if (e->state == PB_PLAYING && e->voice >= 0 && voiceActive(e)) { if (e->mus >= 0) plat_mus_stop(e->voice, false); else plat_snd_stop(e->voice); } // restart
		e->state = PB_PLAYING; e->voice = -1;
		float v = e->vol * e->gain3d * busVca(e->bus) * (busMuted[e->bus] ? 0.0f : 1.0f);
		if (e->mus >= 0) {
			// params set before start() are baked into the stream's gains; later ones go through SetParameter
			e->voice = plat_mus_start(e->mus, v, e->ph, e->pv, e->np);
			if (e->voice >= 0 && (e->paused || busPaused[e->bus])) plat_mus_pause(e->voice, true);
			return;
		}
		if (e->ev < 0) return;
		e->voice = plat_snd_start(e->ev, v, e->pan3d, e->pitch, e->ph, e->pv, e->np);
		if (e->paused || busPaused[e->bus]) plat_snd_pause(e->voice, true);
	}
	void release(EventInstance *e) { if (e) e->released = true; }

	// stop(): the pre-rendered events have no AHDSR release to honour; allowFadeOut keeps the tail the
	// render already contains (one-shots), loops are cut (see ROADMAP: event fade-outs).
	static void stopInstance(EventInstance *e, bool allowFadeOut) {
		if (!e) return;
		if (e->voice >= 0) { if (e->mus >= 0) plat_mus_stop(e->voice, allowFadeOut); else plat_snd_stop(e->voice); }
		e->voice = -1; e->state = PB_STOPPED;
	}

	static EventInstance *CreateInstanceRaw(const char *path) {
		EventInstance *e = allocInstance();
		if (!e) return nullptr;
		snprintf(e->name, sizeof e->name, "%s", path);
		e->snapshot = eventSnapshotName(path);
		e->bus = busOf(path);
		if (!e->snapshot) {
			e->ev = plat_snd_find(path);
			if (e->ev >= 0) plat_snd_info(e->ev, &e->loop, &e->is3D, &e->minDist, &e->maxDist);
			else { e->mus = plat_mus_find(path); if (e->mus >= 0) plat_mus_info(e->mus, &e->loop); }
		}
		return e;
	}

	void Position(EventInstance *e, float px, float py) {
		if (!e) return;
		float cx = 0, cy = 0;
		if (camXp) { cx = *camXp + 320.0f / 2; cy = *camYp + 180.0f / 2; }
		float dx = px - cx, dy = py - cy;
		if (mirrorModeP && *mirrorModeP) dx = -dx;
		// FMOD: listener at z=-345 looking at the z=0 plane, source at z=0
		float dist = sqrtf(dx * dx + dy * dy + 345.0f * 345.0f);
		e->pan3d = dx / dist;
		e->gain3d = dist <= e->minDist ? 1.0f : dist >= e->maxDist ? 0.0f : (e->maxDist - dist) / (e->maxDist - e->minDist);
		applyVoice(e);
	}

	// GetEventDescription / CreateInstance: unknown events return null like ERR_EVENT_NOTFOUND
	static bool eventExists(const char *path) {
		return path && (eventSnapshotName(path) || plat_snd_find(path) >= 0 || strncmp(path, "event:/music/", 13) == 0 ||
			strncmp(path, "event:/new_content/music/", 25) == 0);
	}
	EventInstance *CreateInstance(const char *path, const float *pos) {
		if (!eventExists(path)) return nullptr;
		EventInstance *e = CreateInstanceRaw(path);
		if (e && e->is3D && pos) Position(e, pos[0], pos[1]);
		return e;
	}

	EventInstance *Play(const char *path) { EventInstance *e = CreateInstance(path); if (e) { start(e); release(e); } return e; }
	EventInstance *Play(const char *path, const char *param, float value) {
		EventInstance *e = CreateInstance(path);
		if (e) { e->setParameterValue(param, value); start(e); release(e); }
		return e;
	}
	EventInstance *Play(const char *path, float px, float py) {
		float p[2] = {px, py}; EventInstance *e = CreateInstance(path, p);
		if (e) { start(e); release(e); }
		return e;
	}
	EventInstance *Play(const char *path, float px, float py, const char *param, float value, const char *param2, float value2) {
		float p[2] = {px, py}; EventInstance *e = CreateInstance(path, p);
		if (e) {
			if (param) e->setParameterValue(param, value);
			if (param2) e->setParameterValue(param2, value2);
			start(e); release(e);
		}
		return e;
	}
	void PlayDelayed(const char *path, float delay, float px, float py) {
		for (auto &d : delayed) if (!d.used) { d.used = true; d.t = delay; d.x = px; d.y = py; snprintf(d.path, sizeof d.path, "%s", path); return; }
	}
	EventInstance *Loop(const char *path) { EventInstance *e = CreateInstance(path); if (e) start(e); return e; }
	EventInstance *Loop(const char *path, const char *param, float value) {
		EventInstance *e = CreateInstance(path);
		if (e) { e->setParameterValue(param, value); start(e); }
		return e;
	}
	EventInstance *Loop(const char *path, float px, float py) {
		float p[2] = {px, py}; EventInstance *e = CreateInstance(path, p);
		if (e) start(e);
		return e;
	}
	EventInstance *Loop(const char *path, float px, float py, const char *param, float value) {
		float p[2] = {px, py}; EventInstance *e = CreateInstance(path, p);
		if (e) { e->setParameterValue(param, value); start(e); }
		return e;
	}

	void Pause(EventInstance *e) { if (e) { e->paused = true; applyVoice(e); } }
	void Resume(EventInstance *e) { if (e) { e->paused = false; applyVoice(e); } }
	// cassette_preview "end" = 1 (Cassette.CollectRoutine). The renders are one loop per remix, so the event's end section is replayed on the running loop, timed from a render of the
	// real event with the parameter flipped mid-play (tools/fmod BankRender seq=end): the remix carries on for 0.235 s, fades out (the measured gains, one per 20 ms), and the closing
	// hit (cassette_preview_end, cut from that render; it is the same for every remix) starts 0.49 s after the flip. A pack without that sound just stops the loop.
	static EventInstance *remixEnding = nullptr; static float remixEndT = 0.f, remixEndVol = 1.f;
	static const char *REMIX = "event:/game/general/cassette_preview", *REMIX_END = "event:/game/general/cassette_preview_end";
	static void remixEndUpdate() {
		if (!remixEnding) return;
		EventInstance *e = remixEnding;
		const float before = remixEndT; remixEndT += 1.0f / 60.0f;
		if (e->inUse && !strcmp(e->name, REMIX) && e->state == PB_PLAYING && remixEndT >= 0.235f) {
			static const float fade[10] = {1.f, 0.91f, 0.56f, 0.34f, 0.21f, 0.13f, 0.07f, 0.04f, 0.02f, 0.f};
			const float k = (remixEndT - 0.235f) / 0.02f; const int i = (int)k;
			if (i >= 9) { stopInstance(e, false); e->released = true; }
			else { e->vol = remixEndVol * (fade[i] + (fade[i + 1] - fade[i]) * (k - (float)i)); applyVoice(e); }
		}
		if (before < 0.4945f && remixEndT >= 0.4945f) { Play(REMIX_END); remixEnding = nullptr; }
	}
	void SetParameter(EventInstance *e, const char *param, float value) {
		if (!e) return;
		e->setParameterValue(param, value);
		if (value > 0.f && !strcmp(param, "end") && !strcmp(e->name, REMIX)) {
			if (eventExists(REMIX_END)) { remixEnding = e; remixEndT = 0.f; remixEndVol = e->vol; }
			else { stopInstance(e, false); e->released = true; }
		}
		if (e->mus >= 0 && e->voice >= 0) plat_mus_params(e->voice, e->ph, e->pv, e->np); // live gates (layers, fade, ...)
	}
	void Stop(EventInstance *e, bool allowFadeOut) { if (e) { stopInstance(e, allowFadeOut); e->released = true; } }

	const char *GetEventName(EventInstance *e) { return e ? e->name : ""; }
	bool IsPlaying(EventInstance *e) {
		if (!e || !e->inUse) return false;
		if (e->snapshot) return e->state == PB_PLAYING;
		if (e->state != PB_PLAYING) return false;
		return (e->ev < 0 && e->mus < 0) ? false : (e->voice >= 0 && voiceActive(e));
	}

	// Buses / VCAs. Bus paths: bus:/music, bus:/gameplay_sfx, bus:/ui_sfx, bus:/music/stings
	static int busIndex(const char *path) {
		if (!strcmp(path, "bus:/music")) return BUS_MUSIC;
		if (!strcmp(path, "bus:/gameplay_sfx")) return BUS_GAMEPLAY;
		if (!strcmp(path, "bus:/ui_sfx")) return BUS_UI;
		if (!strcmp(path, "bus:/music/stings")) return BUS_STINGS;
		return -1;
	}
	bool BusPaused(const char *path, int pause) {
		int b = busIndex(path);
		if (b < 0) return false;
		if (pause >= 0) busPaused[b] = pause != 0;
		return busPaused[b];
	}
	bool BusMuted(const char *path, int mute = -1) {
		int b = busIndex(path);
		if (b < 0) return false;
		if (mute >= 0) busMuted[b] = mute != 0;
		return busMuted[b]; // (the decompile returns the paused flag here)
	}
	void BusStopAll(const char *path, bool immediate) {
		int b = busIndex(path);
		if (b < 0) return;
		for (auto &e : pool) if (e.inUse && e.bus == b && !e.snapshot) stopInstance(&e, !immediate);
	}
	float VCAVolume(const char *path, float volume = -1) {
		float *v = !strcmp(path, "vca:/music") ? &vcaMusic : !strcmp(path, "vca:/gameplay_sfx") ? &vcaGameplay : !strcmp(path, "vca:/ui_sfx") ? &vcaUi : nullptr;
		if (!v) return 1;
		if (volume >= 0) *v = volume;
		return *v;
	}
	float MusicVolume() { return VCAVolume("vca:/music"); }
	void SetMusicVolume(float v) { VCAVolume("vca:/music", v); }
	float SfxVolume() { return VCAVolume("vca:/gameplay_sfx"); }
	void SetSfxVolume(float v) { VCAVolume("vca:/gameplay_sfx", v); VCAVolume("vca:/ui_sfx", v); }
	bool PauseMusic() { return BusPaused("bus:/music"); }
	void SetPauseMusic(bool p) { BusPaused("bus:/music", p); }
	bool PauseGameplaySfx() { return BusPaused("bus:/gameplay_sfx"); }
	void SetPauseGameplaySfx(bool p) { BusPaused("bus:/gameplay_sfx", p); BusPaused("bus:/music/stings", p); }
	bool PauseUISfx() { return BusPaused("bus:/ui_sfx"); }
	void SetPauseUISfx(bool p) { BusPaused("bus:/ui_sfx", p); }

	// Snapshots
	EventInstance *CreateSnapshot(const char *name, bool startNow) {
		EventInstance *e = CreateInstanceRaw(name);
		if (e && startNow) start(e);
		return e;
	}
	void ResumeSnapshot(EventInstance *s) { if (s) start(s); }
	bool IsSnapshotRunning(EventInstance *s) { return s && (s->state == PB_PLAYING || s->state == PB_STARTING || s->state == PB_SUSTAINING); }
	void EndSnapshot(EventInstance *s) { if (s) s->state = PB_STOPPED; }
	void CafeSnapshotBegin() { if (!cafeSnapshot) cafeSnapshot = CreateSnapshot("snapshot:/game_10_inside_cafe", false); ResumeSnapshot(cafeSnapshot); } // WaveDashTutorialMachine: Audio.CreateSnapshot("snapshot:/game_10_inside_cafe")
	void CafeSnapshotEnd() { EndSnapshot(cafeSnapshot); }                                                                                                                                      // Audio.ReleaseSnapshot
	void DialogSnapshotBegin() { if (!dialogSnapshot) dialogSnapshot = CreateSnapshot("snapshot:/dialogue_in_progress", false); ResumeSnapshot(dialogSnapshot); } // Textbox / MiniTextbox ctor
	void DialogSnapshotEnd() { EndSnapshot(dialogSnapshot); }
	void PauseSnapshotBegin() { if (!pauseSnapshot) pauseSnapshot = CreateSnapshot("snapshot:/pause_menu", false); ResumeSnapshot(pauseSnapshot); }   // Level.Pause
	void PauseSnapshotEnd() { EndSnapshot(pauseSnapshot); }
	void DashAssistSnapshotBegin() { if (!dashAssistSnapshot) dashAssistSnapshot = CreateSnapshot("snapshot:/game_gen_dash_assist_active", false); ResumeSnapshot(dashAssistSnapshot); }   // Engine.DashAssistFreeze
	void DashAssistSnapshotEnd() { EndSnapshot(dashAssistSnapshot); }
	void WingsSilencedSnapshotBegin() { if (!wingsSnapshot) wingsSnapshot = CreateSnapshot("snapshot:/game_10_bird_wings_silenced", false); ResumeSnapshot(wingsSnapshot); }   // CS10_CatchTheBird
	void WingsSilencedSnapshotEnd() { EndSnapshot(wingsSnapshot); }
	void GrannyCloudsSnapshotBegin() { if (!grannyCloudsSnapshot) grannyCloudsSnapshot = CreateSnapshot("snapshot:/game_10_granny_clouds_dialogue", false); ResumeSnapshot(grannyCloudsSnapshot); }   // CS10_Farewell
	void GrannyCloudsSnapshotEnd() { EndSnapshot(grannyCloudsSnapshot); }
	// Level.Update: AssistSpeedSnapshot = assist_game_speed/assist_speed_<num * 10> (num < 10) or variant_speed/variant_speed_<num * 10> (num 10..16: only 120 / 140 / 160 exist); the snapshots pitch the gameplay sfx and ambience (fit of the amb render: 0.54 .. 0.84, 1.06 .. 1.27)
	void AssistSpeedSnapshotSet(int num) {
		static int cur = 10;
		if (num == cur) return;
		cur = num; EndSnapshot(speedSnapshot); speedSnapshot = nullptr; speedPitch = 1.f;
		static const float lo[5] = {0.54f, 0.57f, 0.65f, 0.74f, 0.84f}; // speeds 5..9
		if (num >= 5 && num < 10) { speedPitch = lo[num - 5]; speedSnapshot = CreateSnapshot("snapshot:/assist_game_speed/assist_speed_50"); }
		else if (num == 12 || num == 14 || num == 16) { speedPitch = num == 12 ? 1.06f : num == 14 ? 1.17f : 1.27f; speedSnapshot = CreateSnapshot("snapshot:/variant_speed/variant_speed_120"); }
	}
	void ReleaseSnapshot(EventInstance *s) { if (s) { s->state = PB_STOPPED; s->inUse = false; } }

	bool MusicUnderwater() { return musicUnderwater; }
	void SetMusicUnderwater(bool v) {
		if (musicUnderwater == v) return;
		musicUnderwater = v;
		if (v) { if (!musicUnderwaterSnapshot) musicUnderwaterSnapshot = CreateSnapshot("snapshot:/underwater"); else ResumeSnapshot(musicUnderwaterSnapshot); }
		else EndSnapshot(musicUnderwaterSnapshot);
	}

	bool SetMusic(const char *path, bool startPlaying, bool allowFadeOut) {
		if (!path || !*path || !strcmp(path, "null")) {
			Stop(currentMusicEvent, allowFadeOut); currentMusicEvent = nullptr; CurrentMusic.clear();
		} else if (strcasecmp(CurrentMusic.c_str(), path) != 0) {
			Stop(currentMusicEvent, allowFadeOut);
			EventInstance *e = CreateInstance(path);
			if (e && startPlaying) start(e);
			currentMusicEvent = e;
			CurrentMusic = GetEventName(e);
			return true;
		}
		return false;
	}
	bool SetAmbience(const char *path, bool startPlaying) {
		if (!path || !*path || !strcmp(path, "null")) {
			Stop(currentAmbientEvent); currentAmbientEvent = nullptr;
		} else if (strcasecmp(GetEventName(currentAmbientEvent), path) != 0) {
			Stop(currentAmbientEvent);
			EventInstance *e = CreateInstance(path);
			if (e && startPlaying) start(e);
			currentAmbientEvent = e;
			return true;
		}
		return false;
	}
	void SetMusicParam(const char *path, float value) { if (currentMusicEvent) currentMusicEvent->setParameterValue(path, value); }
	void SetAltMusic(const char *path) {
		if (!path || !*path) {
			EndSnapshot(mainDownSnapshot); Stop(currentAltMusicEvent); currentAltMusicEvent = nullptr;
		} else if (strcasecmp(GetEventName(currentAltMusicEvent), path) != 0) {
			if (!mainDownSnapshot) mainDownSnapshot = CreateSnapshot("snapshot:/music_mains_mute"); else ResumeSnapshot(mainDownSnapshot);
			Stop(currentAltMusicEvent);
			currentAltMusicEvent = Loop(path);
		}
	}

	// Audio.Update(): finished events are reclaimed, bus pause/VCA changes reach running voices
	void Update() {
		if (!ready) return;
		for (auto &d : delayed) if (d.used && (d.t -= 1.0f / 60.0f) <= 0) { d.used = false; Play(d.path, d.x, d.y); }
		remixEndUpdate();
		for (auto &e : pool) {
			if (!e.inUse || e.snapshot || e.state != PB_PLAYING) continue;
			if (e.ev < 0 && e.mus < 0) { if (e.released) e.inUse = false; continue; }
			if (e.voice < 0 || !voiceActive(&e)) { e.voice = -1; e.state = PB_STOPPED; if (e.released) e.inUse = false; }
			else applyVoice(&e);
		}
		for (auto &e : pool) if (e.inUse && e.released && e.state == PB_STOPPED) e.inUse = false;
		plat_snd_update();
	}
}

// Monocle-side SoundSource component (decompile: Celeste/SoundSource.cs): an event instance that follows its owner.

namespace Audio {
	// map `soundSource` entities: one SoundSource per placed entity, owned by the room (stopped when the room unloads)
	std::vector<SoundSource> roomSources;
	// per-entity SoundSources (Entity.Add(new SoundSource())): key = entity index * 8 + slot; stopped when the room unloads, like the placed `soundSource` entities
	std::map<int, SoundSource> entSources;
	SoundSource &EntSource(int key, float x, float y) { SoundSource &s = entSources[key]; s.ownX = x; s.ownY = y; return s; }
	void RoomSourcesClear() { for (auto &s : roomSources) s.Stop(false); roomSources.clear(); for (auto &kv : entSources) kv.second.Stop(false); entSources.clear(); }
#ifdef __3DS__
	void LogLevelExitSources(const char *step) {
		static bool wroteHeader = false;
		FILE *f = fopen(AUDIO_EXIT_LOG, wroteHeader ? "a" : "w");
		if (!f) return;
		if (!wroteHeader) { writePerfHeader(f); wroteHeader = true; }
		const PerfScene scene = perfScene();
		unsigned count = 0;
		for (auto &e : pool) {
			if (!e.inUse || e.snapshot || e.state != PB_PLAYING || e.voice < 0 || !voiceActive(&e)) continue;
			const char *type = &e == currentMusicEvent ? "music" :
				&e == currentAltMusicEvent ? "alt_music" : &e == currentAmbientEvent ? "ambience" : "event";
			fprintf(f, "exit=%s frame=%u map=%d room=%d type=%s loop=%d paused=%d voice=%d path=%s\n",
			        step, scene.frame, scene.map, scene.room, type, (int)e.loop,
			        (int)(e.paused || busPaused[e.bus]), e.voice, e.name);
			++count;
		}
		fprintf(f, "exit=%s frame=%u map=%d room=%d active=%u\n",
		        step, scene.frame, scene.map, scene.room, count);
		fclose(f);
	}
#endif
	void StopPausedLevelSounds() {
		// Paused one-shots can still have queued samples. Clear them before
		// unpausing the gameplay bus on the way to the chapter or file menu.
		for (auto &d : delayed) {
			if (!d.used) continue;
			const int bus = busOf(d.path);
			if (bus == BUS_GAMEPLAY || bus == BUS_STINGS) d.used = false;
		}
		SetMusic(nullptr, false, false);
		SetAmbience(nullptr);
		BusStopAll("bus:/gameplay_sfx", true);
		BusStopAll("bus:/music/stings", true);
	}
	void RoomSourceAdd(const char *eventPath, float x, float y) {
		if (!eventPath || !*eventPath || !strcmp(eventPath, "null") || roomSources.size() >= 64) return;
		roomSources.emplace_back(); SoundSource &s = roomSources.back();
		s.ownX = x; s.ownY = y;
		s.Play(eventPath);
	}
	void RoomSourcesUpdate() { for (auto &s : roomSources) s.Update(); for (auto &kv : entSources) kv.second.Update(); }
}

// AudioTrackState / AudioState (decompile: AudioState.cs). Parameters are ordered key/value pairs (MEP).

  // textbox.cpp / minitextbox.cpp: the dialogue talker voices follow their box
void game_audio_update() { Audio::Update(); Audio::RoomSourcesUpdate(); tbAudioTick(); miniAudioTick(); }
