// assist.h - declarations from core/assist.cpp that other modules use.
#pragma once

extern DotNetRandom hiccupRnd;
struct AssistMenu { int rows[16]; int n = 0, speedIdx = 0, speedPrev = 0; int sel = 0; };
extern AssistMenu assistMenu;
