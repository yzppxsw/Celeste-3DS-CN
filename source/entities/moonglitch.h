// moonglitch.h - declarations from entities/moonglitch.cpp that other modules use.
#pragma once

Coro mgGlitchRoutine(float duration, bool stayOn);
void mgInvokeFirst();
bool csNodeFind(const char *name, int *x, int *y);
struct LsNode { float x, y, size; std::vector<int> kids; };
struct LsStrike { float x = 0, y = 0, scale = 1.f, height = 0; bool on = false; DotNetRandom rnd; std::vector<LsNode> nodes; Coro co; bool done = false; };
extern std::deque<LsStrike> lsList;
void lsAdd(float x, float y, int seed, float height, float delay = 0.f);
