// floaty.cpp - FloatySpaceBlock (Celeste/FloatySpaceBlock.cs, Farewell): solid blocks that bob on a sine wave, sink while ridden, shove away from a dash and from springs.
//
// Blocks of one tile type that touch form a group (the converter writes the group id after each block's tile cells, and the cells of the group's single auto-tiled grid):
// the first block is the master and drives the group (Group / Jumpthrus / Moves in the decompile); JumpThrus touching a block are carried along.
// OnShake (moving the tile grid and the jumpthru images) is not needed: nothing in the game calls StartShaking on a FloatySpaceBlock.
#include "game_internal.h"
std::map<int, FloatyGroup> floatyGroups; // group id (+ room) -> state; cleared with the entities
void clearFloaty() { floatyGroups.clear(); }
static int floatyKey(const Ent &e) { return e.roomIdx * 1024 + (e.d.tiles.empty() ? 0 : (int)e.d.tiles.back()); }
static bool floatyTouch(const Ent &a, const Ent &b) { // FloatySpaceBlock group test: the other block's rect against this one expanded by 1 px horizontally or vertically
	auto hit = [](int l1, int t1, int r1, int b1, int l2, int t2, int r2, int b2) { return l1 < r2 && r1 > l2 && t1 < b2 && b1 > t2; };
	return hit(a.x - 1, a.y, a.x + a.w + 1, a.y + a.h, b.x, b.y, b.x + b.w, b.y + b.h) || hit(a.x, a.y - 1, a.x + a.w, a.y + a.h + 1, b.x, b.y, b.x + b.w, b.y + b.h);
}
void floatyLoad(Ent &e) { e.startX = e.d.x; e.startY = e.d.y; e.sg = -1; }
static FloatyGroup &floatyGet(int i) {
	Ent &e = ents[(size_t)i]; int key = floatyKey(e);
	auto it = floatyGroups.find(key);
	if (it == floatyGroups.end()) { // first block of the group to update: gather its blocks (same group id and room)
		FloatyGroup g;
		for (size_t k = 0; k < ents.size(); k++) if (ents[k].type == E_FLOATY && !ents[k].removed && floatyKey(ents[k]) == key) g.blocks.push_back((int)k);
		for (size_t k = 0; k < ents.size(); k++) { // JumpThrus touching a member (AddJumpThru)
			if (ents[k].type != E_JUMPTHRU || ents[k].removed) continue;
			for (int m : g.blocks) if (floatyTouch(ents[(size_t)m], ents[k]) || floatyTouch(ents[k], ents[(size_t)m])) { g.jts.push_back((int)k); ents[k].startX = ents[k].x; ents[k].startY = ents[k].y; break; }
		}
		if (!(e.d.flags & 1)) g.sineWave = (float)((((unsigned)(e.d.x * 73856093) ^ (unsigned)(e.d.y * 19349663)) % 6283u)) / 1000.f; // Calc.Random.NextFloat(2 PI) (the game's Random is time-seeded)
		it = floatyGroups.emplace(key, g).first;
	}
	return it->second;
}
void floatyDash(Ent &e, int dx, int dy) { // OnDash: the master's dashEase / dashDirection while it has settled (<= 0.2)
	FloatyGroup &g = floatyGet((int)(&e - &ents[0]));
	if (g.dashEase <= 0.2f) { g.dashEase = 1.f; g.dashX = (float)dx; g.dashY = (float)dy; }
}
void floatyUpdate(int i) {
	FloatyGroup &g = floatyGet(i);
	if (g.blocks.empty() || g.blocks[0] != i) return; // only the master updates the group
	bool rider = false;
	for (int m : g.blocks) if (player.isRidingSolid(ents[(size_t)m])) { rider = true; break; }
	if (!rider) for (int j : g.jts) if (playerRidingJumpThru(ents[(size_t)j])) { rider = true; break; }
	for (int m : g.blocks) // OnStaticMoverTrigger: a bounced spring on a block (Floor: sink 0.5 s, WallLeft / WallRight: shove away)
		for (Ent &sp : ents) if (sp.attached == m && sp.triggered && (sp.type == E_SPRING || sp.type == E_SPRINGL || sp.type == E_SPRINGR)) {
			sp.triggered = false;
			if (sp.type == E_SPRING) g.sinkTimer = 0.5f; else { g.dashEase = 1.f; g.dashX = sp.type == E_SPRINGL ? -1.f : 1.f; g.dashY = 0.f; }
		}
	if (rider) g.sinkTimer = 0.3f; else if (g.sinkTimer > 0.f) g.sinkTimer -= DT;
	g.yLerp = approach(g.yLerp, g.sinkTimer > 0.f ? 1.f : 0.f, 1.f * DT);
	g.sineWave += DT;
	g.dashEase = approach(g.dashEase, 0.f, DT * 1.5f);
	float num = sinf(g.sineWave) * 4.f;
	float qe = g.dashEase * g.dashEase, yoyo = qe <= 0.5f ? qe * 2.f : 1.f - (qe - 0.5f) * 2.f; // Calc.YoYo(Ease.QuadIn(dashEase))
	float vx = yoyo * g.dashX * 8.f, vy = yoyo * g.dashY * 8.f;
	for (int pass = 0; pass < 2; pass++) { // MoveToTarget: platforms without a rider first, then the ones carrying something
		auto step = [&](int idx, bool isJt) {
			Ent &p = ents[(size_t)idx]; bool flag = isJt ? playerRidingJumpThru(p) : player.isRidingSolid(p);
			if ((flag || pass != 0) && (!flag || pass != 1)) {
				float ty = (float)p.startY + 12.f * sineInOut(g.yLerp) + num + vy, tx = (float)p.startX + vx;
				if (isJt) { platMoveToY(idx, ty); platMoveToX(idx, tx); } else { solidMoveV(idx, ty - (p.y + p.remY)); solidMoveH(idx, tx - (p.x + p.remX)); }
			}
		};
		for (int m : g.blocks) step(m, false);
		for (int j : g.jts) step(j, true);
	}
}
