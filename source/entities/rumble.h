// rumble.h - declarations from entities/rumble.cpp that other modules use.
#pragma once

struct RumbleData { bool awake = false, started = false, manual = false, persistent = false; float left = 0, right = 0, rumble = 0, wait = 0; int phase = 0, next = 0; std::vector<int> crumbles; std::vector<std::pair<int, int>> decals; std::string flagKey; };
extern std::deque<RumbleData> rumbleData;
void rumbleManual(float x, float delay);
