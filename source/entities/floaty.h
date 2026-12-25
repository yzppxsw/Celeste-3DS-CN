// floaty.h - declarations from entities/floaty.cpp that other modules use.
#pragma once

struct FloatyGroup { std::vector<int> blocks, jts; bool jtScan = false; float yLerp = 0, sinkTimer = 0, sineWave = 0, dashEase = 0, dashX = 0, dashY = 0; };
extern std::map<int, FloatyGroup> floatyGroups;
void floatyLoad(Ent &e);
void floatyDash(Ent &e, int dx, int dy);
