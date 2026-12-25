// spinners.h - declarations from entities/spinners.cpp that other modules use.
#pragma once

extern std::map<std::string, int> spSubCache;
bool spinnerIsDust(const Ent &e);
struct SpFiller { float ox, oy; int rotq; };
struct CrystalSeg { int gen = 0, first[4] = {0, 0, 0, 0}, n[4] = {0, 0, 0, 0}, page[4] = {-1, -1, -1, -1}; float fx = 0.f, fy = 0.f; const char *col = nullptr; }; // this spinner's quads in the static buffers (-DSPINNER_VBO)
struct CrystalGfx { CrystalSeg vb; int frame = 0; bool q[4] = {false, false, false, false}; std::vector<SpFiller> fill; const char *fgCol = nullptr; int fgSub = -1; int olSub[4] = {-1, -1, -1, -1}; /* the pre-merged black borders of the 4 quarters (tools/convert.py add_crystal_outlines), -1 = not in this asset set */ /* the fg sub id for fgCol (spColorName returns literals; resolved once per colour, not per pass) */ };
extern std::vector<CrystalGfx> crysG;
struct DustNode { int base = 0, overlay = 0; float rot = 0.f, ax = 0.f, ay = 0.f; bool enabled = false; };
struct DustG {
	DotNetRandom rnd; uint32_t seed = 0;
	DustNode nodes[4]; bool nodesMade = false, established = false;
	float posX = 0.f, posY = 0.f, timer = 0.f, offset = 0.f; // Position (the node-pass offset), timer, DustStaticSpinner.offset
	float eyeX = 1.f, eyeY = 0.f, targX = 1.f, targY = 0.f, lookX = 0.f, lookY = 0.f;
	int eyeIndex = 0; bool eyesExist = true, eyesFollow = false, eyesRot = false, dead = false, leftEye = true, rightEye = true;
	int blinkPhase = 0; float blinkWait = -1.f; bool blinking = false;
	float shakeTimer = 0.f, shakeX = 0.f, shakeY = 0.f; float shakeClock = 0.f;
	bool ignore = false; float outX = 0.f, outY = 0.f; int eyeFlip = 1; // DustRotateSpinner / DustTrackSpinner: DustGraphic(ignoreSolids: true), no autoControlEyes; track: outwards (Establish) / EyeFlip
};
extern std::vector<DustG> dustG;
void dustOnHitPlayer(Ent &e);
void dustRender(const Ent &e, float cx, float cy);
void dustEdgesUpdate();
void dustEdgesRender(float cx, float cy); // DustEdges (Depth -48): before the front entities
