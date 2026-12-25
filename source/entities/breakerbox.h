// breakerbox.h - declarations from entities/breakerbox.cpp that other modules use.
#pragma once

struct LgPulse { bool done = false; int phase = 0; float t = 0; };
struct LgRemove { bool done = false; int phase = 0; float t = 0; std::vector<int> blocks; };
struct BreakerData {
	int health = 2; float shakeCounter = 0, sink = 0, sineCounter = 0, sineRate = 1.f, bdx = 0, bdy = 0, shakeTimer = 0, shakeX = 0, shakeY = 0, startX = 0, startY = 0;
	bool flag = false, flip = false, musicSession = false, makeSparks = false, smashParticles = false, shakerOn = false, visible = true, breaking = false, pulseOn = false, removeOn = false;
	int musicProgress = -1; std::string music; Wiggler bounce; Sprite sprite; LgPulse pulse; LgRemove remove;
	bool spikesL = false, spikesR = false, spikesU = false, spikesD = false;
};
extern std::deque<BreakerData> breakerData;
