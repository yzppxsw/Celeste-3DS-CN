// input.cpp - input: the Buttons state the game reads (Celeste.Input).
// (Split out of game.cpp; ported from the decompiled Celeste 1.4.0.0 like the rest.)
// ------------------------------------------------------------------ input
#include "game_internal.h"
float inPadX = 0.f, inPadY = 0.f; // Input.Aim analog (the circle pad): ThreeSixtyDashing
Buttons input;
// Input.LastAim / Input.GetAimVector(defaultFacing) (Celeste/Input.cs): the 8-way snapped (digital) aim; ThreeSixtyDashing normalizes the raw aim instead (the port's
// stick is digital, so it equals the 8-way aim there); DashAssist keeps the last aim while the aim is neutral.
float inLastAimX = 1, inLastAimY = 0;
void getAimVector(int defaultFacing, float *ox, float *oy) {
	float ax, ay; aimValue(&ax, &ay);
	bool analog = assists().ThreeSixtyDashing && inPadX * inPadX + inPadY * inPadY > 0.25f * 0.25f; // the stick beyond the deadzone: Aim.Value is its raw value
	if (analog) { ax = assists().MirrorMode ? -inPadX : inPadX; ay = inPadY; } // VirtualJoystick.InvertedX negates the stick's X
	if (ax == 0.f && ay == 0.f) {
		if (assists().DashAssist) { *ox = inLastAimX; *oy = inLastAimY; return; }
		inLastAimX = (float)defaultFacing; inLastAimY = 0.f;
	} else if (assists().ThreeSixtyDashing) { float l = sqrtf(ax * ax + ay * ay); inLastAimX = ax / l; inLastAimY = ay / l; }
	else if (ax != 0.f && ay != 0.f) { inLastAimX = (float)sgn(ax) * 0.70710677f; inLastAimY = (float)sgn(ay) * 0.70710677f; }
	else { inLastAimX = (float)sgn(ax); inLastAimY = (float)sgn(ay); }
	*ox = inLastAimX; *oy = inLastAimY;
}
bool engDashAssistFreeze = false, engDashAssistFreezePress = false; // Engine.DashAssistFreeze / DashAssistFreezePress
