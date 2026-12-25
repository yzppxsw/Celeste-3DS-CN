// lighting.h - declarations from render/lighting.cpp that other modules use.
#pragma once

bool lgCutoutOf(const struct Ent &e, float &alpha); // EffectCutout components (lighting and bloom)
bool distortWanted();
void distortApply(int gp, float cx, float cy);
extern int fxBaseRt;
static const int LG_H = 194, LG_TOP = 6;
void lightingFree(); // releases the targets and forgets a failed allocation
bool lightingBegin();
void lightingEnd(float cx, float cy);
