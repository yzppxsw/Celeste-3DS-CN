// flingbird.h - declarations from entities/flingbird.cpp that other modules use.
#pragma once

enum { FbWait = 0, FbFling = 1, FbMove = 2, FbWaitLightning = 3, FbLeaving = 4 };
struct FlingBirdD {
	float px = 0, py = 0; int state = FbWait, segIdx = 0; bool lightningRemoved = false, first = true;
	V2 flingSpeed, flingTarget; float flingAccel = 0; float sprX = 0, sprY = 8.f; float alpha = 1.f; // alpha: the TransitionListener fade (sprite.Color)
	std::vector<std::vector<V2>> segs; std::vector<char> waiting;
	Sprite spr; Coro co; int self = -1;
};
extern std::deque<FlingBirdD> flbd;
struct BirdPathD { float px = 0, py = 0, startX = 0, startY = 0, tx = 0, ty = 0, speedMult = 1.f; V2 speed; float maxSpeed = 150.f, lastTrailX = 0, lastTrailY = 0; std::vector<V2> nodes; Sprite spr; Coro co; bool visible = true, active = true; float ox = 16.f, oy = 24.f; };
extern std::deque<BirdPathD> bpthd;
struct FlingIntroD { float px = 0, py = 0; bool crashes = false, startedRoutine = false, emitParticles = false, inCutscene = false; std::vector<V2> nodes; Sprite spr; Coro co; int wall = -1; float sineT = 0; float endX = 0, endY = 0; };
extern std::deque<FlingIntroD> flid;
extern void (*fwIntroCutsceneStart)(int entIdx, bool crashes);
extern void (*fwIntroPostCutsceneSpawn)(int entIdx);
void flingBirdLoad(Ent &e);
void flingBirdDraw(const Ent &e, float cx, float cy, bool front);
void birdPathLoad(Ent &e);
void birdPathDraw(const Ent &e, float cx, float cy, bool front);
void flingIntroLoad(Ent &e);
Coro flingBirdIntroGrab(int ei);
void flingIntroDraw(const Ent &e, float cx, float cy, bool front);
