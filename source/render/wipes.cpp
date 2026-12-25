// wipes.cpp - the area ScreenWipes (AngledWipe, DreamWipe, KeyDoorWipe, WindWipe, DropWipe, FallWipe, HeartWipe), ported from the decompile.
// Each builds its vertex list in 1920x1080 space and fills it as triangles in black (ScreenWipe.WipeColor); StarfieldWipe (Farewell) fills the complement of its stars when wiping in.
#include "game_internal.h"

uint32_t wipeColor = 0x000000FF; // ScreenWipe.WipeColor (black; the Summit ascents wipe white)
void wipeTris(const std::vector<WV> &v) { // ScreenWipe.DrawPrimitives (triangle list, black)
	for (size_t i = 0; i + 2 < v.size(); i += 3) owFillTri(v[i].x * HS, v[i].y * HS, v[i + 1].x * HS, v[i + 1].y * HS, v[i + 2].x * HS, v[i + 2].y * HS, wipeColor);
}
void wipeRect(float x, float y, float w, float h) { rect(x * HS, y * HS, w * HS, h * HS, wipeColor); } // Draw.Rect in the wipe colour
