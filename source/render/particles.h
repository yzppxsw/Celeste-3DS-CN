// particles.h - declarations from render/particles.cpp that other modules use.
#pragma once

struct PV2 { float x = 0.f, y = 0.f; PV2() {} PV2(float a, float b) : x(a), y(b) {} };
static inline PV2 operator*(PV2 v, float f) { return PV2(v.x * f, v.y * f); }
struct PColor { float r = 1.f, g = 1.f, b = 1.f, a = 1.f; PColor() {} PColor(float r_, float g_, float b_, float a_) : r(r_), g(g_), b(b_), a(a_) {} };
static inline PColor operator*(PColor c, float f) { return PColor(c.r * f, c.g * f, c.b * f, c.a * f); }
static inline PColor pcHex(uint32_t rgb) { return PColor(((rgb >> 16) & 255) / 255.f, ((rgb >> 8) & 255) / 255.f, (rgb & 255) / 255.f, 1.f); }
static inline PColor pcLerp(PColor a, PColor b, float t) { return PColor(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t); }
static const float PC_PI = 3.14159265358979f;
extern const PColor pcC_White, pcC_LightGray, pcC_Black, pcC_Aqua, pcC_Red, pcC_Transparent;
extern const PColor pcExt_Player_TwoDashesHairColor , pcExt_Player_FlyPowerHairColor;
extern const PColor pcExt_Water_SurfaceColor;
extern const PColor pcHot[3] , pcCold[3];
enum { PCM_Static, PCM_Choose, PCM_Blink, PCM_Fade };
enum { PFM_None, PFM_Linear, PFM_Late, PFM_InAndOut };
enum { PRM_None, PRM_Random, PRM_SameAsDirection };
struct PChooser { int subs[8]; int n = 0; };
PChooser pcChooser(std::initializer_list<int> l);
int pcTex(const char *name);
struct PType {
	int tex = -1; PChooser chooser; // tex = a sub (Source); chooser.n > 0 = SourceChooser; both empty = Draw.Particle
	PColor color, color2; int colorMode = PCM_Static, fadeMode = PFM_None, rotationMode = PRM_None;
	float speedMin = 0.f, speedMax = 0.f, speedMultiplier = 1.f; mutable float powMul = 1.f, powDt = -1.f, powK = 1.f; /* memo of pow(speedMultiplier, dt): dt is DT or RAW_DT every frame */ PV2 accel; float friction = 0.f, direction = 0.f, directionRange = 0.f;
	float lifeMin = 0.f, lifeMax = 0.f, size = 2.f, sizeRange = 0.f, spinMin = 0.f, spinMax = 0.f; bool spinFlippedChance = false, scaleOut = false, useActualDeltaTime = false;
};
struct Particle {
	const PType *type = nullptr; int tex = -1; bool active = false; PColor color, startColor; float x = 0.f, y = 0.f, sx = 0.f, sy = 0.f, size = 0.f, startSize = 0.f, life = 0.f, startLife = 0.f, rot = 0.f, spin = 0.f;
};
enum { PS_BG = 0, PS_MID = 1, PS_FG = 2 };
extern Particle psBg[400], psMid[400], psFg[800];
extern uint32_t prState;
static inline uint32_t prNext() { prState ^= prState << 13; prState ^= prState >> 17; prState ^= prState << 5; return prState; }
static inline float prFloat() { return (float)(prNext() >> 8) * (1.f / 16777216.f); }
static inline float prFloat(float m) { return prFloat() * m; }
static inline float prRange(float a, float b) { return a + prFloat() * (b - a); }
static inline bool prChoose2() { return prNext() & 1u; }
void pEmit(int sys, const PType &t, float x, float y);
void pEmitDir(int sys, const PType &t, float x, float y, float dir);
void pEmitCol(int sys, const PType &t, float x, float y, PColor c);
void pEmitColDir(int sys, const PType &t, float x, float y, PColor c, float dir);
void pEmitN(int sys, const PType &t, int n, float x, float y, float rx, float ry);
void pEmitNDir(int sys, const PType &t, int n, float x, float y, float rx, float ry, float dir);
void pEmitNColDir(int sys, const PType &t, int n, float x, float y, float rx, float ry, PColor c, float dir);
void psClearRect(int sys, float l, float t, float r, float b, bool inside);
void particlesClearAll();
void particlesUpdate();
void particlesRender(int sys, float cx, float cy);
#include "render/particletypes.h"
bool sceneOnInterval(float interval);
const PType &dustFromSurface(int index);
void dustBurst(float px, float py, float dir, int count = 1, const PType *t = nullptr);
void dustBurstFG(float px, float py, float dir, int count = 1, float range = 4.f, const PType *t = nullptr);
void pEmitterSimulate(int sys, const PType &t, float x, float y, float rx, float ry, float dir, int amount, float interval, float duration); // ParticleEmitter.Simulate
