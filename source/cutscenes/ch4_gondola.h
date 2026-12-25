// ch4_gondola.h - declarations from cutscenes/ch4_gondola.cpp that other modules use.
#pragma once

enum GondolaStates { GS_Stopped, GS_MovingToCenter, GS_InCenter, GS_Shaking, GS_MovingToEnd };
struct Cs04State {
	bool started = false;
	GondolaStates gondolaState = GS_Stopped;
	float gondolaPercent = 0.f, gondolaSpeed = 0.f, shakeTimer = 0.f, loopCloudsAt = 0.f;
	bool autoSnap = false; float theoXOffset = 0.f, playerXOffset = 0.f;
	float anxiety = 0.f;
	Parallax *loopingCloud = nullptr, *bottomCloud = nullptr; WindSnowFG *windSnowFg = nullptr;
	std::vector<ReflTent *> tentacles; BreathingRumbler rumbler; bool hasRumbler = false;
	SoundSource moveLoopSfx, haltLoopSfx;
	bool evil = false; // the BadelineDummy exists
};
extern Cs04State gdl;
void levelRegisterAreaComplete();
void gdlRoomLoad();
bool gdlPreTick();
