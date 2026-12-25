// render_special_blocks.h - declarations from entities/render_special_blocks.cpp that other modules use.
#pragma once

extern int dbActEnt;
extern bool dbActOn;
extern float dbWhiteFill , dbWhiteHeight , dbShakeX , dbShakeY;
void dreamDraw(const Ent &e, float cx, float cy, bool front);
extern unsigned clSerial;
void cassetteBlockDraw(const Ent &e, float cx, float cy, bool front);
uint32_t cassetteColor(const Ent &e);
uint32_t cassetteDisabledColor(uint32_t col);
void cassetteSideDraw(const Ent &e, float cx, float cy);
void seekerBarrierDraw(const Ent &e, float cx, float cy, bool front);
void bladeDraw(const Ent &e, float cx, float cy);
struct MbDebris { uint32_t owner = 0; float x = 0, y = 0, remX = 0, remY = 0, sx = 0, sy = 0, hx = 0, hy = 0, rot = 0, spin = 0, ease = 0, dur = 0, cx = 0, cy = 0, stx = 0, sty = 0, shakeX = 0, shakeY = 0, scale = 1; bool shaking = false, returning = false, col = true, first = false, flip = false; int tex = 0; };
extern std::vector<MbDebris> mbDebrisV;
extern float mpBufAlpha , mpBufTimer , mpDebrisStart;
extern bool mpSwirlOn;
