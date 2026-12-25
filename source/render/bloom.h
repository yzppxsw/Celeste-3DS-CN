// bloom.h - declarations from render/bloom.cpp that other modules use.
#pragma once

struct FxImg { std::string name; int kind = 0, w = 0, h = 0; const uint8_t *px = nullptr; };
extern std::vector<uint8_t> fxBlob;
const FxImg *fxFind(const std::string &name);
struct BloomPt { float x, y, alpha, radius; };
extern std::vector<BloomPt> blPoints;
struct BloomRc { float x, y, w, h, alpha; };
extern std::vector<BloomRc> blRects;
void bloomAddRect(float x, float y, float w, float h, float alpha);
void bloomAddWhite(float x, float y, float w, float h); // the same with alpha 1, many small rects (SeekerBarrierRenderer.OnRenderBloom), drawn as their union
void effectsTargetsReset();
bool bloomBegin();
void bloomApply(float cx, float cy);
void glitchApplyLevel();
void gradeTestDraw(); // debug autorun `gradetest <mode>`: a 16 x 16 block ramp through the GPU grade, over the screen
extern int gradeTestMode;
void bloomEnd();
void gradeApproxApply(); // ColorGrade in Approximate mode: blend quads over the finished world on the screen
