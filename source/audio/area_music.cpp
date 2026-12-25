// area_music.cpp - the music handlers AreaData.OnLevelBegin adds to some chapters (A-sides only):
// OldSiteChaseMusicHandler (Celeste/OldSiteChaseMusicHandler.cs, 2A) and TempleEndingMusicHandler (Celeste/TempleEndingMusicHandler.cs, 5A).
// Both are Global | TransitionUpdate entities added before the Player, so they update before it, on transition frames too.
#include "game_internal.h"

static bool oscOn = false;   // OldSiteChaseMusicHandler in the level
static bool tehOn = false;   // TempleEndingMusicHandler in the level
static float tehStartX = 0.f, tehEndX = 0.f;   // TempleEndingMusicHandler.startX / endX (Awake)

void areaMusicBegin(int mapIdx) { // AreaData.OnLevelBegin (LevelLoader, once per level)
	bool aSide = mapNames[mapIdx][1] == '-';
	int area = mapAreaNumber(mapIdx);
	oscOn = aSide && area == 2;
	tehOn = aSide && area == 5;
	tehStartX = tehEndX = 0.f;
	if (tehOn) for (const Room &r : map.rooms) { // Awake: the bounds of "e-01" (Left) and "e-09" (Right)
		if (r.name == "e-01") tehStartX = (float)r.x;
		else if (r.name == "e-09") tehEndX = (float)(r.x + r.w);
	}
}

void areaMusicUpdate() {
	if (player.dead) return; // Tracker.GetEntity<Player>() == null
	if (oscOn && Audio::CurrentMusic == "event:/music/lvl2/chase") { // OldSiteChaseMusicHandler.Update
		const int num = 1150, num2 = 2832;
		float value = ((float)player.x - (float)num) / (float)(num2 - num);
		Audio::SetMusicParam("escape", value);
	}
	// TempleEndingMusicHandler.Update: `levels` holds every room whose name matches Regex("e\-.*$"), i.e. contains "e-"
	if (tehOn && map.rooms[curRoom].name.find("e-") != std::string::npos && Audio::CurrentMusic == "event:/music/lvl5/mirror") {
		float num = fminf(fmaxf(((float)player.x - tehStartX) / (tehEndX - tehStartX), 0.f), 1.f); // Calc.Clamp
		sessAudio.Music.Layer(1, 1.f - num);
		sessAudio.Music.Layer(5, num);
		sessAudio.Apply();
	}
}
