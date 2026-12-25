// grabby.cpp - GrabbyIcon.cs (LevelLoader adds one to every Level): while Settings.GrabMode is Toggle and the grab toggle is on (Input.GrabCheck), a glove (util/glove, Justify (0.5, 1)) floats
// 16 px above the player's feet. Depth -1000001 (above everything, in world space); the Wiggler(0.1 s, 0.3 Hz) pops it when it switches on or off. Active outside cutscenes only.
#include "game_internal.h"
static bool grabbyEnabled = false; static float grabbySine = 0.f, grabbyCounter = 0.f, grabbyValue = 0.f;
void grabbyUpdate() {
	bool flag = !levelInCutscene() && !player.dead && settings.GrabMode == 2 && input.grabCheck;
	if (flag != grabbyEnabled) { grabbyEnabled = flag; grabbyCounter = 1.f; grabbySine = 0.f; grabbyValue = 1.f; } // Wiggler.Start (StartZero false)
	if (grabbyCounter > 0.f) { grabbySine += (float)M_PI * 2.f * 0.3f * DT; grabbyCounter -= DT / 0.1f; if (grabbyCounter < 0.f) grabbyCounter = 0.f; grabbyValue = cosf(grabbySine) * grabbyCounter; }
}
void grabbyRender(float cx, float cy) {
	if (!grabbyEnabled || player.dead) return;
	static int glove = -2; if (glove == -2) glove = findSub("util/glove");
	if (glove < 0) return;
	float sc = 1.f + grabbyValue * 0.2f; const Sub &u = subs[(size_t)glove];
	drawSub(glove, floorf((float)player.x - cx), floorf((float)player.y - 16.f - cy), u.w / 2.f, (float)u.h, sc, sc);
}
