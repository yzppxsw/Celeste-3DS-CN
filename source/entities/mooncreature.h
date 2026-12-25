// mooncreature.h - declarations from entities/mooncreature.cpp that other modules use.
#pragma once

struct MoonD {
	float px = 0, py = 0, startX = 0, startY = 0, tx = 0, ty = 0, targetTimer = 0, followOffX = 0, followOffY = 0, followingTime = 0;
	V2 speed, bump; bool following = false; int spawn = 0; float bl = 0, br = 0, bt = 0, bb = 0;
	V2 trail[10]; uint32_t trailCol[10]; Sprite spr;
};
extern std::deque<MoonD> moond;
struct PowerNumD { float ease = 0, timer = 0; bool gotKey = false; };
extern std::deque<PowerNumD> pnd;
void moonLoad(Ent &e);
void moonDraw(const Ent &e, float cx, float cy, bool front);
void powerNumLoad(Ent &e);
void powerNumDraw(const Ent &e, float cx, float cy, bool front);

void moonTransitionUpdate();
