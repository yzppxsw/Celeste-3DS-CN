// audio_level.cpp - Level.LoadLevel's audio block and AreaData's per-chapter AudioState (decompile: Level.cs 715-760, AreaData.cs).
// Included at the end of game.cpp; audioLoadLevel() runs whenever a room's entities are (re)loaded.
// sessAudioSet: declared in game.cpp next to sessAudio (resume.cpp restores both) // (sessAudio itself is declared in game.cpp: the cs_<x>.inc ports use Session.Audio too)
#include "game_internal.h"

// AreaData.Mode[mode].AudioState for the maps of mapNames (music, ambience; "" = none)
static AudioState areaAudioState(int idx) {
	static const char *mus[] = {"event:/music/lvl0/intro", "event:/music/lvl1/main", "event:/music/lvl2/beginning", "event:/music/lvl3/intro",
		"event:/music/lvl4/main", "event:/music/lvl5/normal", "event:/music/lvl6/main", "event:/music/lvl7/main", "event:/music/remix/05_mirror_temple",
		"event:/music/remix/06_reflection", "event:/music/remix/01_forsaken_city", "event:/music/remix/02_old_site", "event:/music/remix/03_resort",
		"event:/music/remix/04_cliffside", "event:/music/remix/07_summit", "event:/music/remix/01_forsaken_city", "event:/music/remix/02_old_site",
		"event:/music/remix/03_resort", "event:/music/remix/04_cliffside", "event:/music/remix/05_mirror_temple", "event:/music/remix/06_reflection",
		"event:/music/remix/07_summit", "event:/music/lvl8/main", "event:/music/lvl9/main", "event:/music/remix/09_core", "event:/music/remix/09_core"};
	static const char *amb[] = {"event:/env/amb/00_prologue", "event:/env/amb/01_main", "event:/env/amb/02_dream", "event:/env/amb/03_exterior",
		"event:/env/amb/04_main", "event:/env/amb/05_interior_main", "event:/env/amb/06_main", "", "event:/env/amb/05_interior_main", "event:/env/amb/06_main",
		"event:/env/amb/01_main", "event:/env/amb/02_dream", "event:/env/amb/03_exterior", "event:/env/amb/04_main", "", "event:/env/amb/01_main",
		"event:/env/amb/02_dream", "event:/env/amb/03_exterior", "event:/env/amb/04_main", "event:/env/amb/05_interior_main", "event:/env/amb/06_main", "",
		"event:/env/amb/00_prologue", "event:/env/amb/09_main", "event:/env/amb/09_main", "event:/env/amb/09_main"};
	if (idx == 26) { // AreaData.Areas[10] (Farewell, LostLevels): Mode[0].AudioState = part01 (progress 1), ambience 00_prologue
		AudioState a("event:/new_content/music/lvl10/part01", "event:/env/amb/00_prologue"); a.Music.SetProgress(1); return a;
	}
	if (idx < 0 || idx > 25) return AudioState();
	return AudioState(mus[idx], amb[idx]);
}

// AreaData.GetCheckpointAudioState for Farewell's checkpoints (AreaData.cs, Areas[10].Mode[0].Checkpoints): Session's constructor replaces the Music of the
// area AudioState by the checkpoint's (Ambience is null for all of them: unchanged). Only the Farewell list is ported (the other chapters' checkpoints carry none).
static bool farewellCheckpointAudio(const char *level, AudioTrackState &music) {
	static const char *P = "event:/new_content/music/lvl10/";
	auto set = [&](const char *name) { music = AudioTrackState(); music.Event = std::string(P) + name; };
	if (!strcmp(level, "a-00") || !strcmp(level, "c-00")) { set("part01"); music.SetProgress(1); return true; }
	if (!strcmp(level, "e-00z")) { set("part02"); return true; }
	if (!strcmp(level, "f-door")) { set("intermission_heartgroove"); return true; }
	if (!strcmp(level, "h-00b")) { set("part03"); return true; }
	if (!strcmp(level, "i-00")) { set("cassette_rooms"); music.Param("sixteenth_note", 7.f); return true; }
	if (!strcmp(level, "j-00")) { set("cassette_rooms"); music.Param("sixteenth_note", 7.f); music.SetProgress(3); return true; }
	if (!strcmp(level, "j-16")) { set("final_run"); music.SetProgress(3); return true; }
	return false;
}

void prepareAmbience(int idx) {
	const auto state = areaAudioState(idx);
	plat_prefetch_ambience(state.Ambience.Event.c_str());
}

void audioNewSession() { sessAudioSet = false; }

void audioLoadLevel() {
	if (!sessAudioSet) {
		sessAudio = areaAudioState(mapIndex); sessAudioSet = true;
		if (mapIndex == 26 && curRoom >= 0 && curRoom < (int)map.rooms.size()) farewellCheckpointAudio(map.rooms[curRoom].name.c_str(), sessAudio.Music); // Session(area, checkpoint)
	}
	const Room &r = map.rooms[curRoom];
	if (!r.audDelayAlt) Audio::SetAltMusic(sfxEventByHandle(r.audAlt.c_str()));
	if (!r.audMusic.empty()) sessAudio.Music.SetEvent(sfxEventByHandle(r.audMusic.c_str()));
	if (mapIndex != 23) for (int i = 0; i < 4; i++) sessAudio.Music.Layer(i + 1, r.audLayer[i] ? 1.0f : 0.0f); // IgnoreLevelAudioLayerData: 9A
	if (r.audProgress >= 0) sessAudio.Music.SetProgress(r.audProgress);
	sessAudio.Music.Layer(6, r.audWhisper ? 1.0f : 0.0f);
	if (!r.audAmb.empty()) sessAudio.Ambience.SetEvent(sfxEventByHandle(r.audAmb.c_str()));
	if (r.audAmbProgress >= 0) sessAudio.Ambience.SetProgress(r.audAmbProgress);
	sessAudio.Apply(false);
}

// Trigger.Update for the audio triggers of the current room (MusicTrigger, AltMusicTrigger, MusicFadeTrigger, AmbienceParamTrigger)
float clampedMap(float v, float a, float b, float lo, float hi) { float t = a == b ? 1.0f : (v - a) / (b - a); t = t < 0 ? 0 : t > 1 ? 1 : t; return lo + (hi - lo) * t; }
void audioTriggers(const Player &p) {
	if (curRoom < 0 || curRoom >= (int)map.rooms.size() || !sessAudioSet) return;
	float cx = (float)p.x, cy = (float)p.y + (p.hbT() + p.hbB()) * 0.5f;
	for (Room::AudTrig &t : map.rooms[curRoom].audTrig) {
		bool in = !p.dead && overlap(p.left(), p.top(), p.right(), p.bottom(), t.x, t.y, t.x + t.w, t.y + t.h);
		if (in && !t.inside) { // OnEnter
			t.inside = true;
			if (t.type == 1) {
				if (t.reset) t.oldTrack = Audio::CurrentMusic;
				sessAudio.Music.SetEvent(sfxEventByHandle(t.track.c_str()));
				if (t.progress != 0) sessAudio.Music.SetProgress(t.progress);
				sessAudio.Apply();
			} else if (t.type == 2) Audio::SetAltMusic(sfxEventByHandle(t.track.c_str()));
		}
		if (in) { // OnStay
			if (t.type == 3) {
				bool ltr = t.dir.empty() || t.dir == "leftToRight";
				float v = ltr ? clampedMap(cx, (float)t.x, (float)(t.x + t.w), t.fadeA, t.fadeB) : clampedMap(cy, (float)t.y, (float)(t.y + t.h), t.fadeA, t.fadeB);
				Audio::SetMusicParam(t.parameter.empty() ? "fade" : t.parameter.c_str(), v);
			} else if (t.type == 4) {
				std::string d = t.dir; for (char &c : d) c = (char)tolower((unsigned char)c);
				float L = (float)t.x, R = (float)(t.x + t.w), T = (float)t.y, B = (float)(t.y + t.h), lerp = 1;
				if (d == "lefttoright") lerp = clampedMap(cx, L, R); else if (d == "righttoleft") lerp = clampedMap(cx, R, L);
				else if (d == "toptobottom") lerp = clampedMap(cy, T, B); else if (d == "bottomtotop") lerp = clampedMap(cy, B, T);
				else if (d == "horizontalcenter") lerp = fminf(clampedMap(cx, L, (L + R) / 2), clampedMap(cx, R, (L + R) / 2));
				else if (d == "verticalcenter") lerp = fminf(clampedMap(cy, T, (T + B) / 2), clampedMap(cy, B, (T + B) / 2));
				sessAudio.Ambience.Param(t.parameter.c_str(), clampedMap(lerp, 0, 1, t.from, t.to));
				sessAudio.Apply();
			}
		} else if (t.inside) { // OnLeave
			t.inside = false;
			if (t.type == 1 && t.reset) { sessAudio.Music.SetEvent(t.oldTrack.c_str()); sessAudio.Apply(); }
			else if (t.type == 2 && t.reset) Audio::SetAltMusic(nullptr);
		}
	}
}
