// gondola.h - declarations from entities/gondola.cpp that other modules use.
#pragma once

struct GondolaSt {
	int ent = -1; bool inCliffside = true, brokenLever = false, breaking = false;
	float rot = 0.f, rotSpeed = 0.f;                    // Rotation / RotationSpeed
	float startX = 0.f, startY = 0.f, destX = 0.f, destY = 0.f; // Start / Destination
	Sprite front;                                       // GFX.SpriteBank.Create("gondola"): idle / pull
	int topSub = -1, backSub = -1, leftSub = -1, rightSub = -1, lever0 = -1, lever1 = -1;
	bool leverPulled = false; float leverTimer = 0.f, leverX = 0.f, leverY = -52.f, leverRot = 0.f; bool leverVisible = true; // Lever: Sprite(idle lever00 / pulled lever01 for 0.5 s)
	float breakVX = 0.f, breakVY = 0.f;                // BreakLeverRoutine speed
	float leftX = 0.f, leftY = 0.f, rightX = 0.f, rightY = 0.f; // LeftCliffside / RightCliffside entity positions
};
extern GondolaSt gnd;
float gondolaX();
float gondolaY();
void gondolaSetPosition(float x, float y);
void gondolaRoomLoad();
void gondolaGetRotatedFloorPositionAt(float x, float y, float *ox, float *oy);
void gondolaBreakLever();
void gondolaCancelPullSides();
void gondolaLeverPull();
void gondolaDrawBack(const Ent &e, float cx, float cy);
