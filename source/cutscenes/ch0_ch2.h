// ch0_ch2.h - declarations from cutscenes/ch0_ch2.cpp that other modules use.
#pragma once

extern float lvShakeTimer , lvShakeClock;
extern int lvShakeX , lvShakeY;
void levelShake(float time = 0.3f);
void levelDirectionalShake(float dx, float dy, float time = 0.3f);
extern std::vector<int> brTiles;
extern DotNetRandom brFallRnd;
struct Haha;
Haha &hahaAdd(float x, float y, const char *ifSet, bool sfx, float sx, float sy);
void mirrorShatterFx(float px, float py, const Sprite &g);
struct HahaSprite { float percent = 0, duration = 2.4f, animTimer = 0; };
struct Haha {
	float x = 0, y = 0, timer = 0; int counter = 0; bool enabled = false; std::string ifSet; bool autoSfx = false; float sfxX = 0, sfxY = 0, sfxClock = 0;
	std::vector<HahaSprite> has;
	void setEnabled(bool v) { if (!enabled && v) { timer = 0; counter = 0; } enabled = v; } // Hahaha.Enabled setter
};
extern std::deque<Haha> hahas;
Haha &hahaAdd(float x, float y, const char *ifSet = "", bool sfx = false, float sx = 0, float sy = 0);
extern std::vector<std::pair<int, std::string>> hahaFollow;
void peTextRender();
struct PeText { bool active = false; std::u32string text; std::vector<float> fade; float wait = 0; size_t idx = 0; float px = 960.f, py = 540.f; };
extern PeText peText;
void cs00GrannyRoom();
bool startCs00Granny();
void t1Room();
void t2Room();
Coro cs02Journal();
void cs02JournalEnd(bool);
struct MirrorData {
	Sprite glass, refl; bool smashed = false, smashEnded = false, updateShine = true, autoRefl = true, hasRefl = false, interact = false, rendered = false;
	float shineAlpha = 0.5f, shineOffset = 0.f, rx = 0.f, ry = 0.f; int badeline = 0, slot = -1;
	BHair hair; // reflectionHair (Color BadelineOldsite.HairColor, Border black)
};
extern std::deque<MirrorData> mirrors;
MirrorData *mirrorOf(const Ent &e);
void bridgeStopCollapseLoop();
