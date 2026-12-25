// temple.h - declarations from entities/temple.cpp that other modules use.
#pragma once

struct PlayerSeekerData {
	bool awake = false, enabled = false, tween = false, tweenNew = false;
	Sprite spr; V2 speed, dashDirection; int facing = 1; float trailTimerA = 0.f, trailTimerB = 0.f; float dashTimer = 0.f, tweenT = 0.f, camFromX = 0.f, camFromY = 0.f;
	Co intro;
};
extern PlayerSeekerData psk;
extern std::vector<EntData> tmplSeekerSpawns;
struct ShockwaveSpawn { float x, y; };
extern std::vector<ShockwaveSpawn> tmplShockSpawns;
void templeDraw(const Ent &e, float cx, float cy, bool front);
