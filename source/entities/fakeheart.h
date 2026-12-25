// fakeheart.h - declarations from entities/fakeheart.cpp that other modules use.
#pragma once

struct FhOrb {
	float x = 0, y = 0, consumeDelay = 0, burstSpeed = 0, bdx = 0, bdy = 0, alpha = 1.f, percent = 0, duration = 0, rot = 0, sx = 1.f, sy = 1.f, tx = 0, ty = 0;
	SimpleCurve curve{}; bool curved = false, hasTarget = false, dead = false;
};
struct FhPoem { // Poem (Tag HUD | FrozenUpdate): the heart sprite (GuiSpriteBank heartgem3) and 80 streak particles around it
	bool on = false; float alpha = 0, textAlpha = 1, offX = 0, particleSpeed = 1, shake = 0, timer = 0;
	struct P { float dx, dy, percent, duration; } p[80];
	USprite heart; GuiTex snow, side; bool broke = false; std::string text; uint32_t color = 0xFFFFFFFFu; float heartAlpha = 1.f; int mode = 3;
	void particleReset(P &q, float percent) { float a = prFloat() * 6.2831855f; q.dx = cosf(a); q.dy = sinf(a); q.percent = percent; q.duration = 0.5f + prFloat() * 0.5f; }
};
struct FakeHeartS {
	bool active = false, formation = false, formWas = false; float x = 0, y = 0, fAlpha = 1.f, fFade = 0.f; int ent = -1; std::vector<int> walls;
	std::vector<FhOrb> orbs; FhPoem poem; int orbSub = -2;
	bool birdOn = false; float birdX = 0, birdY = 0, birdTrail = 0.f; Sprite bird; bool birdInit = false;
	EventInstance *sfx = nullptr; bool done = false;
	bool real = false, completeArea = false, collected = false; int mode = 0; Coro co; // real: HeartGem.Collect for a crystal heart (own Coroutine, not a Level cutscene)
};
extern FakeHeartS fh;
extern int fhRightWall;
int fhAddBarrier(float x, float y, float w, float h);
void fhRemoveCameraTrigger(const Ent &h);
void fhCollect(int i);
extern int fhPoemRt , fhSmokeRt , fhTempRt;
extern bool glowGpuOn;
int magicGlowNoiseTex(const uint8_t *n);
void absorbOrbAdd(std::vector<FhOrb> &orbs, float x, float y, bool target, float tx, float ty); // new AbsorbOrb(position, into / target)
void absorbOrbUpdate(FhOrb &o);
void absorbOrbsUpdate(std::vector<FhOrb> &orbs);
void absorbOrbsRender(const std::vector<FhOrb> &orbs, float cx, float cy, const char *tex);
