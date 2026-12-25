// puffer.h - declarations from entities/puffer.cpp that other modules use.
#pragma once

struct PufferD {
	float px = 0, py = 0, remX = 0, remY = 0;
	int state = 0; // 0 Idle, 1 Hit, 2 Gone
	float startX = 0, startY = 0, anchorX = 0, anchorY = 0, lastSpeedX = 0, lastSpeedY = 0, lastSineX = 0, lastSineY = 0;
	V2 hitSpeed; float goneTimer = 0, cannotHitTimer = 0, alertTimer = 0, cantExplodeTimer = 0, playerAliveFade = 0, eyeSpin = 0;
	float lastPlayerX = 0, lastPlayerY = 0; V2 scale = v2(1.f, 1.f); V2 facing = v2(1.f, 1.f);
	float curve[6] = {0, 0, 0, 0, 0, 0}; // returnCurve: begin, end, control
	SineW idleSine; Wiggler bounceW, inflateW; Sprite spr; bool collidable = true;
};
extern std::deque<PufferD> pfd;
void pufferLoad(Ent &e);
void pufferDraw(const Ent &e, float cx, float cy, bool front);
