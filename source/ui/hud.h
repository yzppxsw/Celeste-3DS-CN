// hud.h - declarations from ui/hud.cpp that other modules use.
#pragma once

void hudFmtTime(uint64_t ticks, char *out, size_t n);
void hudTotal(int *hearts, int *cass);
int hudSkullSide();
void hudDrawCas(float x, float cy);
void hudDrawHeart(float x, float cy, bool owned);
struct HmState { bool on = false; int idx = -1; std::string left, right; float height = 0, approach = 0, ease = 0, pulse = 0, t = 0; };
extern HmState hm;
extern std::map<std::string, std::string> hmDialog;
extern bool hmDialogTried;
void hudDraw();
void hudHeightWarm(); // read the height display's strings ahead of the first one
void btIcon(const char *name, float x, float y, float scale);
extern ScreenWipe *deathWipe;
struct RmhCell { int x, y, w, h; };
extern std::map<std::string, RmhCell> rmhCells;
#include "ui/routebar.h"
