// level_render.h - declarations from render/level_render.cpp that other modules use.
#pragma once

static const int TC_SZ = 254, TC_SLOTS = 12, TC_BAKES = 2;
struct TileChunk { int rt = -1; int layer = -1, kx = 0, ky = 0; bool valid = false, empty = false; int used = -1; };
extern TileChunk tcPool[TC_SLOTS];
extern int tcFrame;
void drawTiles(int layer, float cx, float cy);
void drawDecals(const std::vector<Decal> &ds, float cx, float cy);
void drawEntTiles(const Ent &e, float cx, float cy);
void movingPlatformLinesRender(float cx, float cy);
void tentacleSpikeDraw(const Ent &e, float cx, float cy);
struct SpeedRingFx { float x, y, nx, ny, lerp; };
extern std::vector<SpeedRingFx> speedRings;
extern int drawCullPad;
void drawEntity(const Ent &e, float cx, float cy, bool front);
void cassettePassDraw(float cx, float cy, bool front);
