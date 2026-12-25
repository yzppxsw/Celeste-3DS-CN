// render_blocks.h - declarations from entities/render_blocks.cpp that other modules use.
#pragma once

static inline int e3Hash(int a, int b, int c) { unsigned h = (unsigned)a * 73856093u ^ (unsigned)b * 19349663u ^ (unsigned)c * 83492791u; h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15; return (int)(h & 0x7fffffff); }
void e3Tile(int sub, int tx, int ty, float dx, float dy, uint32_t tint = 0u);
void touchSwitchDraw(const Ent &e, float cx, float cy, bool front);
void switchGateDraw(const Ent &e, float cx, float cy, bool front);
void crackedBlockDraw(const Ent &e, float cx, float cy, bool front);
void pedestalDraw(const Ent &e, float cx, float cy, bool front);
void eyeballDraw(const Ent &e, float cx, float cy, bool front);
