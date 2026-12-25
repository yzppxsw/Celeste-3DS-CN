// playback.h - declarations from entities/playback.cpp that other modules use.
#pragma once

struct PbTile { int x, y, ti, tj; };
struct PbData { uint32_t seed = 0; std::vector<PbTile> tiles; };
extern std::deque<PbData> pbd;
struct KpcData { float timer = 0; };
extern std::deque<KpcData> kpd;
void wdStart(int machineEnt);
bool wdInCutscene();
struct WdmData { float insideEase = 0, cameraEase = 0, noiseT = 0, neonT = 0, noiseSx = 1, noiseSy = 1, tNoiseInt = 0; bool inside = false; int wall = -1; };
extern std::deque<WdmData> wdmd;
void pbLoad(Ent &e);
void kpcLoad(Ent &e);
void wdmLoad(Ent &e);
void pbDraw(const Ent &e, float cx, float cy, bool front);
void kpcDraw(const Ent &e, float cx, float cy, bool front);
void wdmDraw(const Ent &e, float cx, float cy, bool front);
