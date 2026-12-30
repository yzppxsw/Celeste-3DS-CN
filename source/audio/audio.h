// audio.h - declarations from audio/audio.cpp that other modules use.
#pragma once

uint32_t audioHash(const char *s);
enum PlaybackState { PB_PLAYING, PB_SUSTAINING, PB_STOPPED, PB_STARTING, PB_STOPPING };
enum AudioBus { BUS_GAMEPLAY, BUS_MUSIC, BUS_UI, BUS_STINGS, BUS_COUNT };
struct EventInstance {
	bool inUse = false;
	char name[96] = {};
	int ev = -1;            // plat_snd event handle; -1 = known to the banks but not renderable yet (silent)
	int mus = -1;           // plat_mus event handle when the event is streamed music
	int voice = -1;         // plat_snd voice id, or the plat_mus id for music
	bool snapshot = false;
	bool loop = false, is3D = false;
	float minDist = 360, maxDist = 480;
	int bus = BUS_GAMEPLAY;
	PlaybackState state = PB_STOPPED;   // before start()
	bool released = false, paused = false;
	float vol = 1, pitch = 1, gain3d = 1, pan3d = 0;
	int np = 0; uint32_t ph[6]; float pv[6]; char pn[6][24];

	void setParameterValue(const char *param, float value) {
		uint32_t h = audioHash(param);
		for (int i = 0; i < np; i++) if (ph[i] == h) { pv[i] = value; return; }
		if (np < 6) { ph[np] = h; pv[np] = value; snprintf(pn[np], sizeof pn[np], "%s", param); np++; }
	}
	float getParameterValue(const char *param) const {
		uint32_t h = audioHash(param);
		for (int i = 0; i < np; i++) if (ph[i] == h) return pv[i];
		return 0;
	}
};
namespace Audio {
extern EventInstance pool[256];
extern EventInstance *currentMusicEvent , *currentAltMusicEvent , *currentAmbientEvent;
extern EventInstance *mainDownSnapshot , *musicUnderwaterSnapshot;
extern std::string CurrentMusic;
struct Delayed { bool used = false; float t = 0, x = 0, y = 0; char path[96]; };
extern Delayed delayed[32];
void Init();
void SetCamera(const float *x, const float *y);
void SetMirrorFlag(const uint8_t *p);
void start(EventInstance *e);
void release(EventInstance *e);
void Position(EventInstance *e, float px, float py);
EventInstance *CreateInstance(const char *path, const float *pos = nullptr);
EventInstance *Play(const char *path);
EventInstance *Play(const char *path, const char *param, float value);
EventInstance *Play(const char *path, float px, float py);
EventInstance *Play(const char *path, float px, float py, const char *param, float value, const char *param2 = nullptr, float value2 = 0);
void PlayDelayed(const char *path, float delay, float px, float py);
void Pause(EventInstance *e);
void Resume(EventInstance *e);
void SetParameter(EventInstance *e, const char *param, float value);
void Stop(EventInstance *e, bool allowFadeOut = true);
bool IsPlaying(EventInstance *e);
void BusStopAll(const char *path, bool immediate = false);
float MusicVolume();
void SetPauseMusic(bool p);
void SetPauseGameplaySfx(bool p);
bool BusPaused(const char *path, int pause = -1); // Audio.BusPaused: pause = 0 / 1 sets, -1 only reads
EventInstance *CreateSnapshot(const char *name, bool startNow = true);
void ResumeSnapshot(EventInstance *s);
void EndSnapshot(EventInstance *s);
void CafeSnapshotBegin();
void CafeSnapshotEnd();
void DialogSnapshotBegin();
void DialogSnapshotEnd();
void PauseSnapshotBegin();
void PauseSnapshotEnd();
void DashAssistSnapshotBegin();
void DashAssistSnapshotEnd();
void WingsSilencedSnapshotBegin();
void WingsSilencedSnapshotEnd();
void GrannyCloudsSnapshotBegin();
void GrannyCloudsSnapshotEnd();
void AssistSpeedSnapshotSet(int num);
bool SetMusic(const char *path, bool startPlaying = true, bool allowFadeOut = true);
bool SetAmbience(const char *path, bool startPlaying = true);
void SetMusicParam(const char *path, float value);
void SetAltMusic(const char *path);
void Update();
} // namespace Audio
struct SoundSource {
	EventInstance *instance = nullptr;
	std::string EventName;
	bool Playing = false, is3D = false, isOneshot = false;
	float posX = 0, posY = 0;     // SoundSource.Position (offset from the owner)
	float ownX = 0, ownY = 0;     // owner Entity.Position, refreshed by UpdateSfxPosition
	void UpdateSfxPosition() { if (is3D && instance) Audio::Position(instance, posX + ownX, posY + ownY); }
	SoundSource &Play(const char *path, const char *param = nullptr, float value = 0) {
		Stop();
		EventName = path ? path : "";
		instance = Audio::CreateInstance(path);
		if (instance) {
			is3D = instance->is3D; isOneshot = !instance->loop;
			if (is3D) Audio::Position(instance, posX + ownX, posY + ownY);
			if (param) instance->setParameterValue(param, value);
			Audio::start(instance);
			Playing = true;
		}
		return *this;
	}
	SoundSource &Param(const char *param, float value) { if (instance) Audio::SetParameter(instance, param, value); return *this; }
	SoundSource &Pause() { if (instance) Audio::Pause(instance); Playing = false; return *this; }
	SoundSource &Resume() { if (instance && instance->paused) { Audio::Resume(instance); Playing = true; } return *this; }
	SoundSource &Stop(bool allowFadeout = true) { Audio::Stop(instance, allowFadeout); instance = nullptr; Playing = false; return *this; }
	void Update() { // SoundSource.Update: follow the owner, drop a finished one-shot
		UpdateSfxPosition();
		if (isOneshot && instance && instance->state == PB_PLAYING && !Audio::IsPlaying(instance)) { Audio::release(instance); instance = nullptr; Playing = false; }
	}
};
namespace Audio {
extern std::vector<SoundSource> roomSources;
extern std::map<int, SoundSource> entSources;
SoundSource &EntSource(int key, float x, float y);
void RoomSourcesClear();
void StopPausedLevelSounds();
#ifdef __3DS__
void LogLevelExitSources(const char *step);
#endif
void RoomSourceAdd(const char *eventPath, float x, float y);
} // namespace Audio
struct AudioTrackState {
	std::string Event;
	void SetEvent(const char *e) { if (Event != e) { Event = e; Parameters.clear(); } } // AudioTrackState.Event setter clears the parameters
	AudioTrackState &SetProgress(int v) { return Param("progress", (float)v); }
	int Progress() const { for (auto &p : Parameters) if (p.first == "progress") return (int)p.second; return 0; }
	std::vector<std::pair<std::string, float>> Parameters;
	AudioTrackState &Param(const char *key, float value) {
		for (auto &p : Parameters) if (p.first == key) { p.second = value; return *this; }
		Parameters.push_back({key, value}); return *this;
	}
	AudioTrackState &Layer(int index, float value) { char k[16]; snprintf(k, sizeof k, "layer%d", index); return Param(k, value); }
};
struct AudioState {
	AudioTrackState Music, Ambience;
	AudioState() {}
	AudioState(const char *music, const char *ambience) { Music.Event = music ? music : ""; Ambience.Event = ambience ? ambience : ""; }
	void Apply(bool forceSixteenthNoteHack = false) {
		bool flag = Audio::SetMusic(Music.Event.c_str(), false);
		if (Audio::currentMusicEvent) {
			for (auto &p : Music.Parameters)
				if (p.first != "sixteenth_note" || forceSixteenthNoteHack) Audio::SetParameter(Audio::currentMusicEvent, p.first.c_str(), p.second);
			if (flag) Audio::start(Audio::currentMusicEvent);
		}
		flag = Audio::SetAmbience(Ambience.Event.c_str(), false);
		if (!Audio::currentAmbientEvent) return;
		for (auto &p : Ambience.Parameters) Audio::SetParameter(Audio::currentAmbientEvent, p.first.c_str(), p.second);
		if (flag) Audio::start(Audio::currentAmbientEvent);
	}
	void Stop(bool allowFadeOut = true) { Audio::SetMusic(nullptr, false, allowFadeOut); Audio::SetAmbience(nullptr); }
};
void tbAudioTick();
void miniAudioTick();
