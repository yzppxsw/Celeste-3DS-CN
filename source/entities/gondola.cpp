// gondola.cpp - Gondola (Celeste/Gondola.cs): the Golden Ridge cable car. A Solid(Position, 64, 8) whose car, roof, lever, back image, rope and the two cliffside ends are
// drawn here; its swing (Rotation / RotationSpeed) and the lever break are driven by CS04_Gondola (cutscenes/ch4_gondola.cpp).
//
// The map holds one gondola (4A room d-10, active). Position is the centre of the car base: Hitbox.Position.X = -32, so the entity's x is Position.X - 32.
// Start = Position at load, Destination = the node. An inactive gondola (data `active` false) sits at Destination with a JumpThru deck instead.
#include "game_internal.h"

GondolaSt gnd;

float gondolaX() { return (float)ents[(size_t)gnd.ent].x + 32.f; } // Gondola.X (Position)
float gondolaY() { return (float)ents[(size_t)gnd.ent].y; }
void gondolaSetPosition(float x, float y) { Ent &e = ents[(size_t)gnd.ent]; e.x = (int)floorf(x) - 32; e.y = (int)floorf(y); } // Position = ... (the port keeps integer solids)

void gondolaRoomLoad() { // Gondola ctor + Added
	gnd = GondolaSt(); gnd.front.data = nullptr;
	for (size_t i = 0; i < ents.size(); i++) {
		if (ents[i].type != E_GONDOLA) continue;
		const Ent &e = ents[i]; gnd.ent = (int)i; gnd.inCliffside = !(e.d.flags & 1);
		gnd.startX = (float)e.d.x; gnd.startY = (float)e.d.y; gnd.destX = (float)e.d.nx; gnd.destY = (float)e.d.ny;
		gnd.front.create("gondola"); gnd.front.play("idle");
		gnd.topSub = findSub("objects/gondola/top"); gnd.backSub = findSub("objects/gondola/back");
		gnd.leftSub = findSub("objects/gondola/cliffsideLeft"); gnd.rightSub = findSub("objects/gondola/cliffsideRight");
		gnd.lever0 = findSub("objects/gondola/lever00"); gnd.lever1 = findSub("objects/gondola/lever01");
		gnd.leftX = gnd.startX - 124.f; gnd.leftY = gnd.startY;                 // LeftCliffside = Position + (-124, 0)
		gnd.rightX = gnd.destX + 144.f; gnd.rightY = gnd.destY - 104.f;         // RightCliffside = Destination + (144, -104)
		if (!gnd.inCliffside) gnd.leverVisible = false;                         // Lever.Visible = false
		break;
	}
}

void gondolaUpdate(int i) { // Gondola.Update
	if (i != gnd.ent) return;
	if (gnd.inCliffside) {
		float num = (sgn(gnd.rot) == sgn(gnd.rotSpeed)) ? 8.f : 6.f;
		if (fabsf(gnd.rot) < 0.5f) num *= 0.5f;
		if (fabsf(gnd.rot) < 0.25f) num *= 0.5f;
		gnd.rotSpeed += -sgn(gnd.rot) * num * DT;
		gnd.rot += gnd.rotSpeed * DT;
		gnd.rot = fmaxf(-0.4f, fminf(0.4f, gnd.rot));
		if (fabsf(gnd.rot) < 0.02f && fabsf(gnd.rotSpeed) < 0.2f) gnd.rot = gnd.rotSpeed = 0.f;
	}
	if (!gnd.brokenLever) gnd.leverRot = gnd.rot; // UpdatePositions
	gnd.front.update(DT);
	if (gnd.leverPulled) { gnd.leverTimer += DT; if (gnd.leverTimer >= 0.5f) gnd.leverPulled = false; } // Lever "pulled" (0.5 s) -> "idle"
	if (gnd.breaking) { // BreakLeverRoutine
		gnd.leverX += gnd.breakVX * DT; gnd.leverY += gnd.breakVY * DT;
		gnd.leverRot += 2.f * DT;
		gnd.breakVY += 400.f * DT;
	}
}
void gondolaGetRotatedFloorPositionAt(float x, float y, float *ox, float *oy) { // Gondola.GetRotatedFloorPositionAt(x, y = 52)
	float vx = cosf(gnd.rot + (float)M_PI / 2.f), vy = sinf(gnd.rot + (float)M_PI / 2.f);
	float px = -vy, py = vx;
	*ox = gondolaX() + 0.f + vx * y - px * x; *oy = gondolaY() - 52.f + vy * y - py * x;
}
void gondolaBreakLever() { gnd.brokenLever = true; gnd.breaking = true; gnd.breakVX = 240.f; gnd.breakVY = -130.f; } // BreakLever: Coroutine(BreakLeverRoutine)
static void gondolaPullSides() { gnd.front.play("pull"); }
void gondolaCancelPullSides() { gnd.front.play("idle"); }
void gondolaLeverPull() { gnd.leverPulled = true; gnd.leverTimer = 0.f; } // Lever.Play("pulled")

// Draw.Line(a, b, color): 1px column / row runs, clipped to the view so the long rope costs at most the visible length
static void gondolaLine(float x0, float y0, float x1, float y1, uint32_t c) {
	float dx = x1 - x0, dy = y1 - y0, t0 = 0.f, t1 = 1.f;
	auto clip = [&](float p, float q) { if (p == 0.f) return q >= 0.f; float r = q / p; if (p < 0.f) { if (r > t1) return false; if (r > t0) t0 = r; } else { if (r < t0) return false; if (r < t1) t1 = r; } return true; };
	if (!(clip(-dx, x0 + 1.f) && clip(dx, (float)VIEW_W + 1.f - x0) && clip(-dy, y0 + 1.f) && clip(dy, (float)VIEW_H + 1.f - y0))) return;
	decoLine(x0 + dx * t0, y0 + dy * t0, x0 + dx * t1, y0 + dy * t1, c);
}
static void gondolaRopeEnds(float *ax, float *ay, float *bx, float *by) { // Rope.Render anchors: (LeftCliffside.Position + (40, -12)).Floor(), (RightCliffside.Position + (-40, -4)).Floor()
	*ax = floorf(gnd.leftX + 40.f); *ay = floorf(gnd.leftY - 12.f); *bx = floorf(gnd.rightX - 40.f); *by = floorf(gnd.rightY - 4.f);
}
void gondolaDrawBack(const Ent &e, float cx, float cy) { // back (depth 9000), Rope (8999), cliffsides (8998)
	if ((int)(&e - &ents[0]) != gnd.ent) return;
	float px = gondolaX(), py = gondolaY();
	if (gnd.backSub >= 0) drawSubRot(gnd.backSub, px - cx, py - 52.f - cy, subs[gnd.backSub].w * 0.5f, 12.f, 1.f, 1.f, gnd.rot);
	float ax, ay, bx, by; gondolaRopeEnds(&ax, &ay, &bx, &by);
	float ddx = bx - ax, ddy = by - ay, dl = sqrtf(ddx * ddx + ddy * ddy); if (dl > 0.f) { ddx /= dl; ddy /= dl; } // SafeNormalize
	float v4x = px - ddx * 6.f, v4y = py - 55.f - ddy * 6.f, v5x = px + ddx * 6.f, v5y = py - 55.f + ddy * 6.f;
	for (int i = 0; i < 2; i++) {
		gondolaLine(ax - cx, ay + (float)i - cy, v4x - cx, v4y + (float)i - cy, 0x000000FF);
		gondolaLine(v5x - cx, v5y + (float)i - cy, bx - cx, by + (float)i - cy, 0x000000FF);
	}
	if (gnd.leftSub >= 0) drawSub(gnd.leftSub, gnd.leftX - cx, gnd.leftY - cy, 0.f, (float)subs[gnd.leftSub].h);               // JustifyOrigin(0, 1)
	if (gnd.rightSub >= 0) drawSub(gnd.rightSub, gnd.rightX - cx, gnd.rightY - cy, 0.f, (float)subs[gnd.rightSub].h * 0.5f, -1.f, 1.f); // JustifyOrigin(0, 0.5), Scale.X = -1
}
void gondolaDrawFront(float cx, float cy) { // the Gondola entity itself (depth -10500): front sprite, roof image, lever
	if (gnd.ent < 0 || gnd.ent >= (int)ents.size() || ents[(size_t)gnd.ent].type != E_GONDOLA || ents[(size_t)gnd.ent].removed) return;
	float px = gondolaX(), py = gondolaY();
	int fs = gnd.front.curSub();
	if (fs >= 0) drawSubRot(fs, px - cx, py - 52.f - cy, subs[fs].w * 0.5f, 12.f, 1.f, 1.f, gnd.rot);
	if (gnd.topSub >= 0) drawSubRot(gnd.topSub, px - cx, py - 52.f - cy, subs[gnd.topSub].w * 0.5f, 12.f, 1.f, 1.f, atan2f(gnd.destY - gnd.startY, gnd.destX - gnd.startX)); // top.Rotation = Calc.Angle(Start, Destination)
	int ls = gnd.leverPulled ? gnd.lever1 : gnd.lever0;
	if (gnd.leverVisible && ls >= 0) drawSubRot(ls, px + gnd.leverX - cx, py + gnd.leverY - cy, 40.f, 12.f, 1.f, 1.f, gnd.leverRot);
}

// This module's cutscene starters, hooks and events (called once from registerGameHooks, core/hooks.cpp).
void registerGondolaHooks() {
	csAddRoomHook(gondolaRoomLoad);
}
