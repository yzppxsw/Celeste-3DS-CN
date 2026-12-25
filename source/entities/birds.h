// birds.h - declarations from entities/birds.cpp that other modules use.
#pragma once

extern DotNetRandom birdRnd;
struct BCtl { int kind = 0, v = 0; std::string text; GuiTex tex; };
struct BirdGui { float offY = 16.f; int owner = -1; bool inScene = false, open = false; float scale = 0; int addFrame = -1; std::string infoText; GuiTex infoTex; bool infoIsTex = false; std::vector<BCtl> ctl; };
struct Bnp { Sprite spr; int mode = 6; int facing = -1; int tween = -1; int gui = -1; };
extern std::deque<Bnp> bnp;
extern std::deque<BirdGui> bgui;
#define BN(i) ents[(size_t)(i)]
Bnp &bnpOf(int i);
void birdsRideSolid(int si, int dx, int dy); // Solid.MoveH/VExact riders: call before the solid moves
BCtl bcBtn(int prompt);
BCtl bcStr(const std::string &s);
int bnpGuiSpec(int owner, const std::string &info, std::vector<BCtl> controls);
std::vector<BCtl> bcV(const BCtl &a);
std::vector<BCtl> bcV(const BCtl &a, const BCtl &b);
std::vector<BCtl> bcV(const BCtl &a, const BCtl &b, const BCtl &c);
std::vector<BCtl> bcV(const BCtl &a, const BCtl &b, const BCtl &c, const BCtl &d, const BCtl &e);
int spDash(int i);
void bnpGuiAdd(BirdGui &g);
void bnpGuiUpdate(BirdGui &g);
Coro bnpShowTutorial(int i, int g, bool caw);
Coro bnpHideTutorial(int i);
Coro bnpStartleAndFlyAway(int i);
void cs00EndingStart(int bird);
void birdLoad(Ent &e);
void birdUpdate(int i);
void birdDraw(const Ent &e, float cx, float cy);
struct CodeBird {
	Sprite spr; int co = -1;
	float x = 0, y = 0, sx = 0, sy = 0, ox = 0, oy = 0, dx = 0, dy = 0, timer = 0; // Position, speed, origin, dash vector
	uint32_t color = 0; bool frozenTag = false, removed = false;
	float scaleY = 1, heartScale = 0;
};
struct SatData {
	CodeBird b[5];
	bool enabled = false, pulseVis = false, frozenTag = false, pendingGem = false;
	uint32_t pulseCol = 0;
	int order[5] = {0, 1, 2, 3, 4}; // the birds list order (cumulatively shuffled)
	int coPulse = -1, coUnlock = -1;
	std::vector<std::string> inputs;
	float flyX = 0, flyY = 0, gemX = 0, gemY = 0;
	int heartEnt = -1;
	float bloomAlpha = 0; bool unlockBloom = false; // unlockBloom: UnlockGem's BloomPoint(birdFlyPosition, Alpha, 32)
	Sprite noise; int sDish = -1, sLight = -1, sComputer = -1, sScreen = -1, sShine = -1;
};
extern std::deque<SatData> sats;
extern SData satBirdData, satNoiseData;
void satelliteLoad(Ent &e);
void satelliteUpdate(int i);
void satelliteDraw(const Ent &e, float cx, float cy, bool front);
