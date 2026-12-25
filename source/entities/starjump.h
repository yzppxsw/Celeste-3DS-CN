// starjump.h - declarations from entities/starjump.cpp that other modules use.
#pragma once

struct SjRay { float x = 0, y = 0, percent = 0, duration = 0, width = 0, length = 0; };
struct SjController { bool on = false; float minY = 0, maxY = 0, camOffTimer = 0; SjRay rays[100]; float vx[600], vy[600], va[600]; int vcount = 0; };
extern SjController sjc;
void sjControllerUpdate();
struct SjImg { int sub = -1; float x = 0, y = 0; bool center = false; float sx = 1, sy = 1; };
struct SjBlock { std::vector<SjImg> imgs; };
extern std::vector<SjBlock> sjBlocks;
void sjBlockRender(const Ent &e, float cx, float cy);
struct FallFx { bool exists = false, enabled = false; float fade = 0.f, speedMultiplier = 1.f; float x[50], y[50], speed[50]; int color[50]; };
extern FallFx fallFx;
void fallEffectsUpdate();
void fallEffectsRender(float cx, float cy);
struct SjEnd {
	bool active = false, waiting = true, shaking = false, hidingNorthernLights = false, charactersSpinning = false, baddyCircling = false, hasRumbler = false;
	float playerStartX = 0, playerStartY = 0, cameraStartX = 0, cameraStartY = 0;
	float anxietyFade = 0, maddySine = 0, maddySineTarget = 0, maddySineAnchorY = 0; // anxietyFade only feeds Distort.Anxiety (not modelled)
	int tentacleIndex = 0; std::vector<ReflTent *> tentacles; SoundSource shakingLoopSfx;
	int pendingLoad = 0; // OnEndOfFrame / the scene swap: 1 = room "00" (skipped), 2 = room "04" with Player.IntroTypes.Fall
};
extern SjEnd sje;
bool sjEndStarter();
