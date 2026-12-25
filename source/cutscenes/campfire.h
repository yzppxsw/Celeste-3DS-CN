// campfire.h - declarations from cutscenes/campfire.cpp that other modules use.
#pragma once

void sjRoomLoad();
void sjEndReset();
struct BonfireSt { int ent = -1, mode = 0; bool activated = false; Sprite spr; SoundSource loopSfx; float brightness = 0.f, multiplier = 0.f, lightAlpha = 0.f; Wiggler wig; };
extern BonfireSt bonfire;
void bonfireSetMode(int mode);
void bonfireRoomLoad();
void bonfireUpdate();
void bonfireRender(const Ent &e, float cx, float cy);
void plateauRender(const Ent &e, float cx, float cy);
struct CfQuestion {
	std::string id, ask, answer, boxName; LPage page; bool hasPortrait = false;
	PSprite *ps = nullptr; PAnim *anim = nullptr; int frame = 0; float timer = 0.f; int side = -1; int size = 160;
};
struct CfOption {
	int q = 0; std::string go; std::vector<int> onlyIfAsked, notIfAsked; bool canRepeat = false; float highlight = 0.f;
};
extern std::vector<CfQuestion> cfQs;
extern std::vector<int> cfCurrent;
extern std::vector<CfOption> cfOptData;
void cfHud();
struct LevelFadeWipe : FadeWipe {
	std::function<void()> OnUpdate; // FadeWipe.OnUpdate (called after every ScreenWipe.Update)
	using FadeWipe::FadeWipe;
	void update() override { FadeWipe::update(); if (OnUpdate) OnUpdate(); }
	void render() override { // FadeWipe.Render: black * (WipeIn ? 1 - CubeIn(p) : CubeOut(p))
		if (removed) return;
		float a = WipeIn ? 1.f - easeCubeIn(fminf(Percent, 1.f)) : easeCubeOut(fminf(Percent, 1.f));
		if (a > 0.f) rect(-1.f, -1.f, (float)VIEW_W + 2.f, (float)VIEW_H + 2.f, (uint32_t)(a * 255.f));
	}
};
typedef std::shared_ptr<LevelFadeWipe> LvlWipePtr;
extern std::list<LvlWipePtr> lvlWipes;
LvlWipePtr lvlWipeNew(bool wipeIn, std::function<void()> onComplete = nullptr);
void lvlWipeTick();
void lvlWipeRender();
Coro lvlWipeWait(LvlWipePtr w);
void cfTick();
extern float cfTheoCampX , cfTheoCampY , cfPlayerCampX , cfPlayerCampY;
extern int cfBonfireEnt , cfPlateauEnt;
Actor *cfTheo();
void theoGravity(Actor &a);
void starJumpBegin(Actor *theo, float playerStartX, float playerStartY, float camStartX, float camStartY);
void cfRoomLoad();
