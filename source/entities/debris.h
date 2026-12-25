// debris.h - declarations from entities/debris.cpp that other modules use.
#pragma once

struct DebrisPiece {
	float x = 0, y = 0, remX = 0, remY = 0, sx = 0, sy = 0, lifeTimer = 0, alpha = 1, fadeLerp = 0, rot = 0, scaleX = 1, scaleY = 1;
	int rotateSign = 1; bool flipX = false, flipY = false, hasHitGround = false, playSound = true, dreaming = false, dead = false; char tileset = '1'; float dreamSine = 0; int sub = -1;
};
extern std::vector<DebrisPiece> debrisList;
DebrisPiece &debrisInit(float x, float y, char tileset, bool playSound = true);
void debrisBlastFrom(DebrisPiece &d, float fx, float fy);
