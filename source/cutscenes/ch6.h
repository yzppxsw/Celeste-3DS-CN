// ch6.h - declarations from cutscenes/ch6.cpp that other modules use.
#pragma once

void tentaclesRemoveAll();
bool g6PreTick();
void g6RoomLoad();
Coro cs06Reflection(float targetX);
void cs06ReflectionEnd(bool);
void bossMidRoomLoad();
struct BcOrb { // NPC06_Badeline_Crying.Orb: a floating orb whose Routine is replaced by Circle / Absorb
	float x = 0, y = 0, tx = 0, ty = 0, vx = 0, vy = 0, ease = 0.2f, reset = 0.f, cease = 0.f, offset = 0.f, fromX = 0.f, fromY = 0.f, toX = 0.f, toY = 0.f, p = 0.f;
	int mode = 0; bool needTarget = true, started = false; // 0 Float, 1 Circle, 2 Absorb
};
extern SoundSource bcLoop;
extern std::vector<std::shared_ptr<BcOrb>> bcOrbs;
void be6Hud();
void bcRoomLoad();
bool bcPreTick();
