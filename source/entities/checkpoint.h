// checkpoint.h - declarations from entities/checkpoint.cpp that other modules use.
#pragma once

extern std::set<std::string> ckptSeen[32];
struct CkData { Sprite sp, flash; bool flashOn = false; float sine = (float)M_PI / 2.f, fade = 1.f; int bg = -1;
	bool lit = false; int easeState = 0; float easeP = 0.f, lightA = 0.f, bloomA = 0.f, lightS = 16.f, lightE = 32.f; }; // TurnOn's light / bloom and EaseLightsOn (0 none, 1 starts next update, 2 running)
extern std::deque<CkData> ckpts;
void checkpointLoad(Ent &e);
void checkpointUpdate(int i);
void checkpointDraw(const Ent &e, float cx, float cy, bool front);
