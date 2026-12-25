// decalfx.h - declarations from render/decalfx.cpp that other modules use.
#pragma once

struct DecalFx { Wiggler wig; float rot = 0.f; /* kind 7: FinalFlagDecalImage.Rotation */ int kind = 0; float p[7] = {0, 0, 0, 0, 0, 0, 0}; std::vector<float> mox, moy; /* kind 6: ReflectionOffset per mask (mirror.cpp) */ std::vector<int> frames; float frame = 0.f, sineTimer = 0.f, windMult = 1.f, offset = 0.f; float smokeTimer = 0.f; /* kind 8: the ParticleEmitter's timer */ int scared = 2, scaredFrame = 0; float scaredT = 0.f; /* kind 11: hidden 0, return 1, idle 2, hide 3 */ };
extern std::vector<DecalFx> decalFxs;
bool decalFxDraw(const Decal &d, float cx, float cy);
void decalSmokeRoomLoaded(); // Decal.CreateSmoke: SimulateCycle when the current room's decals are added
struct ConfettiP { float x, y, sx, sy, timer, percent, duration, alpha, approach; uint32_t color; };
extern std::vector<std::vector<ConfettiP>> confettiSets;
