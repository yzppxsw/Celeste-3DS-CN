// lightning.cpp - Celeste/Lightning.cs and Celeste/LightningRenderer.cs (Farewell, area 10).
// Lightning: a hitbox (w - 2, h - 2) at (1, 1) that kills on touch, toggled by whether it is in view (OnInterval 0.25 s collidable / 0.05 s not, per-block offset),
// an optional MoveRoutine between its position and its first node (Ease.SineInOut over moveTime). LightningRenderer (Global, Depth -1000100): the tile map of all blocks,
// their outline edges (ToggleEdges / RebuildEdges), the 8 Bolt coroutines drawn into the 160x160 GameplayBuffers.Lightning target (sampled PointWrap by each block),
// the edge strokes (DrawSimpleLightning / DrawBezierLightning) and the Fade pulse. Ported 1:1 apart from:
//  - the bolt target needs plat_rt_* (3DS only; the host has no render targets, so blocks show nothing there, edges draw on both) and the premultiplied blending of the XNA target
//    is the straight-alpha blend of plat_rt (emulator-only: unverified on hardware);
//  - CustomBloom (OnRenderBloom) is not rendered (Bloom is state only in this port); (Shatter / RemoveRoutine / PulseRoutine: entities/breakerbox.cpp);
//  - Calc.Random draws (bolt shapes, seeds, toggleOffset) use the particle RNG (visual only).
// d.flags: moveTime in milliseconds (bits 0-14) | perLevel << 15 (convert.py ent_flags); the first node is d.nx / d.ny (== d.x / d.y without one).
#include "game_internal.h"

std::deque<LgData> lgd;

static bool lgOnInterval(float interval, float offset) { return (int)((sceneTime - offset - DT) / interval) < (int)((sceneTime - offset) / interval); } // Scene.OnInterval(interval, offset)
int lgRandInt(int a, int b) { return a + (int)(prFloat() * (float)(b - a)); } // Calc.Random.Range(int, int)
uint32_t lgRandSeed() { return (uint32_t)(prFloat() * 2147483647.f); } // (uint)Calc.Random.Next()
static inline float lgSineInOut(float t) { return -(cosf(PC_PI * t) - 1.f) / 2.f; }

float lgW(const Ent &e) { return (float)(e.d.w - 2); } // Entity.Width = Collider.Width
float lgH(const Ent &e) { return (float)(e.d.h - 2); }

void lightningLoad(Ent &e) {
	const EntData &d = e.d;
	if (!(d.flags & 0x8000) && hasFlag("disable_lightning")) { e.removed = true; return; } // Level.LoadLevel: perLevel || !Session.GetFlag("disable_lightning")
	LgData g; g.moveTime = (float)(d.flags & 0x7FFF) / 1000.f; g.moves = d.nx != d.x || d.ny != d.y;
	g.sx = (float)d.x; g.sy = (float)d.y; g.ex = (float)d.nx; g.ey = (float)d.ny; g.toggleOffset = prFloat();
	e.aux = (int)lgd.size(); lgd.push_back(g);
	e.startX = d.x; e.startY = d.y; e.fx = (float)d.x; e.fy = (float)d.y; e.x = d.x; e.y = d.y; e.w = d.w; e.h = d.h; e.collidable = true; e.visible = true;
}

static bool lgInView(const Ent &e) {
	return e.fx + lgW(e) > camX - 16.f && e.fy + lgH(e) > camY - 16.f && e.fx < camX + 320.f + 16.f && e.fy < camY + 180.f + 16.f; // Lightning.InView
}
static void lgMoveStep(Ent &e, LgData &g) { // MoveRoutine / Move: the coroutine runs until it yields once per frame
	if (!g.moves) return;
	if (g.started) g.at = fminf(fmaxf(g.at + DT / g.moveTime, 0.f), 1.f); // after the yield: at = Clamp(at + DeltaTime / moveTime)
	g.started = true;
	for (;;) {
		float t = lgSineInOut(g.at);
		float ax = g.backward ? g.ex : g.sx, ay = g.backward ? g.ey : g.sy, bx = g.backward ? g.sx : g.ex, by = g.backward ? g.sy : g.ey;
		e.fx = ax + (bx - ax) * t; e.fy = ay + (by - ay) * t; // Vector2.Lerp
		if (g.at >= 1.f) { g.backward = !g.backward; g.at = 0.f; continue; } // the next Move starts in the same step (no yield between them)
		break;
	}
	e.x = (int)floorf(e.fx); e.y = (int)floorf(e.fy);
}
void updateLightning(int i) {
	Ent &e = ents[i]; LgData &g = lgd[e.aux];
	if (e.collidable && lgOnInterval(0.25f, g.toggleOffset)) { e.collidable = e.visible = lgInView(e); } // ToggleCheck
	if (!e.collidable && lgOnInterval(0.05f, g.toggleOffset)) { e.collidable = e.visible = lgInView(e); }
	lgMoveStep(e, g);
}
void lightningColliders(int i, int hl, int ht, int hr, int hb) { // PlayerCollider(OnPlayer): Hitbox(w - 2, h - 2, 1, 1)
	Ent &e = ents[i]; LgData &g = lgd[e.aux]; Player &p = player;
	float l = e.fx + 1.f, t = e.fy + 1.f, r = l + lgW(e), b = t + lgH(e);
	if (!((float)hl < r && (float)hr > l && (float)ht < b && (float)hb > t)) return;
	if (g.disappearing || assists().Invincible) return; // Lightning.OnPlayer: !disappearing && !Invincible
	int num = sgn((float)p.x - e.fx); if (num == 0) num = -1;
	p.die("lightning", true, (float)num, 0.f); // Player.Die(Vector2.UnitX * num)
}

// ------------------------------------------------------------------ LightningRenderer
LightningRendererState lr;
// LightningRenderer.AmbientSfx (DisposeOnTransition = false): Level.LoadLevel starts it when the room added a Lightning, stops it otherwise;
// RemoveRoutine stops it; it ends with the scene (levelSoundsEnd).
static SoundSource lgAmbient;
void lightningAmbienceRoomLoaded() {
	bool any = false; for (const Ent &e : ents) if (e.type == E_LIGHTNING && !e.removed) { any = true; break; }
	if (any) { if (!lgAmbient.Playing) lgAmbient.Play("event:/new_content/env/10_electricity"); } else lightningAmbienceStop();
}
void lightningAmbienceStop() { lgAmbient.Stop(); }
void clearLightning() { lgd.clear(); lr.list.clear(); lr.tiles.clear(); lr.edges.clear(); lr.dirty = false; lr.sig = 0; }
static inline int64_t lgKey(int tx, int ty) { return ((int64_t)tx << 32) ^ (uint32_t)ty; }
static bool lgInside(int tx, int ty) { return lr.tiles.count(lgKey(tx, ty)) > 0; }
static int lgPixelSub = -2;
float lgRight(const Ent &e) { return e.fx + 1.f + lgW(e); } // Entity.Right: Position.X + Collider.Right (Collider.Left 1 + Width w - 2)
float lgBottom(const Ent &e) { return e.fy + 1.f + lgH(e); }

static void lgRebuildEdges() {
	lr.dirty = false; lr.edges.clear();
	if (lr.list.empty()) return;
	static const int dirs[4][2] = {{0, -1}, {0, 1}, {-1, 0}, {1, 0}};
	for (int idx : lr.list) {
		Ent &item = ents[idx];
		for (int i = (int)item.fx / 8; (float)i < lgRight(item) / 8.f; i++)
			for (int j = (int)item.fy / 8; (float)j < lgBottom(item) / 8.f; j++)
				for (int k = 0; k < 4; k++) {
					int vx = dirs[k][0], vy = dirs[k][1], v2x = -vy, v2y = vx;
					if (lgInside(i + vx, j + vy) || (lgInside(i - v2x, j - v2y) && !lgInside(i + vx - v2x, j + vy - v2y))) continue;
					int c3x = i, c3y = j, c4x = i + v2x, c4y = j + v2y;
					float v5x = 4.f + (float)(vx - v2x) * 4.f, v5y = 4.f + (float)(vy - v2y) * 4.f;
					int num = 1;
					auto add = [&]() {
						LgEdge ed; ed.ent = idx; ed.ax = (float)c3x * 8.f + v5x - item.fx; ed.ay = (float)c3y * 8.f + v5y - item.fy; ed.bx = (float)c4x * 8.f + v5x - item.fx; ed.by = (float)c4y * 8.f + v5y - item.fy;
						ed.minx = fminf(ed.ax, ed.bx); ed.miny = fminf(ed.ay, ed.by); ed.maxx = fmaxf(ed.ax, ed.bx); ed.maxy = fmaxf(ed.ay, ed.by); ed.visible = true; lr.edges.push_back(ed);
					};
					while (lgInside(c4x, c4y) && !lgInside(c4x + vx, c4y + vy)) {
						c4x += v2x; c4y += v2y; num++;
						if (num > 8) { add(); num = 0; c3x = c4x; c3y = c4y; }
					}
					if (num > 0) add();
				}
	}
}
static bool lgEdgeInView(const LgEdge &ed, int vl, int vt, int vr, int vb) {
	const Ent &p = ents[ed.ent];
	return (float)vl < p.fx + ed.maxx && (float)vr > p.fx + ed.minx && (float)vt < p.fy + ed.maxy && (float)vb > p.fy + ed.miny;
}
static void lgToggleEdges(bool immediate = false) {
	int vl = (int)camX - 4, vt = (int)camY - 4, vr = vl + (int)(320.f) + 8, vb = vt + (int)(180.f) + 8;
	for (size_t i = 0; i < lr.edges.size(); i++) {
		LgEdge &ed = lr.edges[i]; float off = (float)i * 0.01f;
		if (immediate) ed.visible = lgEdgeInView(ed, vl, vt, vr, vb);
		else if (!ed.visible && lgOnInterval(0.05f, off) && lgEdgeInView(ed, vl, vt, vr, vb)) ed.visible = true;
		else if (ed.visible && lgOnInterval(0.25f, off) && !lgEdgeInView(ed, vl, vt, vr, vb)) ed.visible = false;
	}
}
void lightningRendererUpdate() { // LightningRenderer.Update (Tags.Global | TransitionUpdate: runs during room transitions too)
	uint64_t sig = 1469598103934665603ull; std::vector<int> live;
	for (size_t i = 0; i < ents.size(); i++) if (ents[i].type == E_LIGHTNING && !ents[i].removed) { live.push_back((int)i); sig = (sig ^ (uint64_t)(i + 1)) * 1099511628211ull; }
	if (sig != lr.sig) { // Track / Untrack of the blocks added or removed with the room
		lr.sig = sig; lr.list = live; lr.tiles.clear();
		for (int idx : live) { const Ent &b = ents[idx]; for (int i = b.startX / 8; i < (b.startX + b.d.w) / 8; i++) for (int j = b.startY / 8; j < (b.startY + b.d.h) / 8; j++) lr.tiles.insert(lgKey(i, j)); }
		lr.dirty = true;
	}
	if (lr.dirty) lgRebuildEdges();
	lgToggleEdges();
	if (lr.list.empty()) return;
	if (!lr.boltsInit) { // Awake: 4 pairs of (fcf579 x1.0, 8cf7e2 x0.35)
		lr.boltsInit = true;
		for (int i = 0; i < 4; i++) { LgBolt a; a.color = 0xFCF579FFu; a.scale = 1.f; lr.bolts.push_back(a); LgBolt b; b.color = 0x8CF7E2FFu; b.scale = 0.35f; lr.bolts.push_back(b); }
	}
	for (LgBolt &b : lr.bolts) b.update();
	if (lr.updateSeeds) {
		if (sceneOnInterval(0.1f)) lr.edgeSeed = lgRandSeed();
		if (sceneOnInterval(0.7f)) lr.leapSeed = lgRandSeed();
	}
}
void lightningRendererReset() { lr.updateSeeds = true; lr.fade = 0.f; } // LightningRenderer.Reset (Level.LoadLevel)

static uint32_t lgPseudoRand(uint32_t &seed) { seed ^= seed << 13; seed ^= seed >> 17; return seed; }
static float lgPseudoRange(uint32_t &seed, float mn, float mx) { return mn + (float)(lgPseudoRand(seed) & 0x3FF) / 1024.f * (mx - mn); }
static uint32_t lgHash(float x, float y) { uint32_t a, b; memcpy(&a, &x, 4); memcpy(&b, &y, 4); return a + b; } // Vector2.GetHashCode: X.GetHashCode() + Y.GetHashCode()

static void lgQuad(std::vector<PVtx> &v, float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, float u, float vv, float r, float g, float b, float a) {
	auto P = [&](float x, float y) { PVtx p; p.x = x; p.y = y; p.u = u; p.v = vv; p.r = r; p.g = g; p.b = b; p.a = a; v.push_back(p); };
	P(x0, y0); P(x1, y1); P(x2, y2); P(x0, y0); P(x2, y2); P(x3, y3);
}
struct LgCol { float r, g, b, a; };
static LgCol lgColor(uint32_t rgba, float mul) { return {(float)(rgba >> 24) / 255.f * mul, (float)((rgba >> 16) & 255) / 255.f * mul, (float)((rgba >> 8) & 255) / 255.f * mul, mul}; } // Color * float (premultiplied bytes scale)
static void lgTri(std::vector<PVtx> &v, float x0, float y0, float x1, float y1, float x2, float y2, const LgCol &c, float u, float vv) {
	for (int k = 0; k < 3; k++) { PVtx p; p.x = k == 0 ? x0 : k == 1 ? x1 : x2; p.y = k == 0 ? y0 : k == 1 ? y1 : y2; p.u = u; p.v = vv; p.r = c.r; p.g = c.g; p.b = c.b; p.a = c.a; v.push_back(p); }
}
// Draw.Line(start, end, color, thickness): the 1x1 pixel stretched to (length, thickness) at `start`, rotated by the line's angle (origin top-left)
static void lgLine(std::vector<PVtx> &v, float sx, float sy, float ex, float ey, const LgCol &c, float thick, float u, float vv) {
	float dx = ex - sx, dy = ey - sy, len = sqrtf(dx * dx + dy * dy); float ang = atan2f(dy, dx), co = cosf(ang), si = sinf(ang);
	float px = -si * thick, py = co * thick, lx = co * len, ly = si * len;
	lgQuad(v, sx, sy, sx + lx, sy + ly, sx + lx + px, sy + ly + py, sx + px, sy + py, u, vv, c.r, c.g, c.b, c.a);
}
static void lgDrawFat(std::vector<PVtx> &v, uint32_t seed, float ax, float ay, float bx, float by, float size, float gap, const LgCol &col, float u, float vv) { // DrawFatLightning
	seed += lgHash(ax, ay) + lgHash(bx, by);
	float dx = bx - ax, dy = by - ay, num = sqrtf(dx * dx + dy * dy); float ux = dx / num, uy = dy / num, tx = -uy, ty = ux; // TurnRight
	float x4 = ax, y4 = ay; int num2 = 1; lgPseudoRange(seed, 0.f, 6.2831855f); float num3 = 0.f;
	do {
		num3 += lgPseudoRange(seed, 10.f, 14.f);
		float x5 = ax + ux * num3, y5 = ay + uy * num3;
		if (num3 < num) { float r = lgPseudoRange(seed, 0.f, 6.f); x5 += (float)num2 * tx * r; y5 += (float)num2 * ty * r; } else { x5 = bx; y5 = by; }
		float x6 = x5, y6 = y5;
		if (gap > 0.f) { x6 = x4 + (x5 - x4) * (1.f - gap); y6 = y4 + (y5 - y4) * (1.f - gap); lgLine(v, x4, y4, x5 + ux, y5 + uy, col, size * 0.5f, u, vv); }
		lgLine(v, x4, y4, x6 + ux, y6 + uy, col, size, u, vv);
		x4 = x5; y4 = y5; num2 = -num2;
	} while (num3 < num);
}
static void lgDrawSimple(std::vector<PVtx> &v, uint32_t seed, float px, float py, float ax, float ay, float bx, float by, const LgCol &c, float thickness, float u, float vv) { // DrawSimpleLightning
	seed += lgHash(ax, ay) + lgHash(bx, by);
	ax += px; ay += py; bx += px; by += py;
	float dx = bx - ax, dy = by - ay, num = sqrtf(dx * dx + dy * dy); float ux = dx / num, uy = dy / num, tx = -uy, ty = ux;
	ax += tx; ay += ty; bx += tx; by += ty;
	float x4 = ax, y4 = ay; int num2 = (lgPseudoRand(seed) % 2 != 0) ? 1 : -1; lgPseudoRange(seed, 0.f, 6.2831855f); float num4 = 0.f;
	do {
		float num7 = lgPseudoRange(seed, 0.f, 4.f); num4 += 4.f + num7;
		float x5 = ax + ux * num4, y5 = ay + uy * num4;
		if (num4 < num) { x5 += (float)num2 * tx * num7 - tx; y5 += (float)num2 * ty * num7 - ty; } else { x5 = bx; y5 = by; }
		lgTri(v, x4 - tx * thickness, y4 - ty * thickness, x5 - tx * thickness, y5 - ty * thickness, x5 + tx * thickness, y5 + ty * thickness, c, u, vv);
		lgTri(v, x4 - tx * thickness, y4 - ty * thickness, x5 + tx * thickness, y5 + ty * thickness, x4, y4, c, u, vv);
		x4 = x5; y4 = y5; num2 = -num2;
	} while (num4 < num);
}
static void lgDrawBezier(std::vector<PVtx> &v, uint32_t seed, float px, float py, float ax, float ay, float bx, float by, float anchor, int steps, const LgCol &c, float u, float vv) { // DrawBezierLightning
	seed += lgHash(ax, ay) + lgHash(bx, by);
	ax += px; ay += py; bx += px; by += py;
	float dx = bx - ax, dy = by - ay, l = sqrtf(dx * dx + dy * dy); if (l != 0.f) { dx /= l; dy /= l; } float tx = -dy, ty = dx; // SafeNormalize().TurnRight()
	float cx = (bx + ax) / 2.f + tx * anchor, cy = (by + ay) / 2.f + ty * anchor;
	auto pt = [&](float t, float *ox, float *oy) { float r = 1.f - t; *ox = r * r * ax + 2.f * r * t * cx + t * t * bx; *oy = r * r * ay + 2.f * r * t * cy + t * t * by; }; // SimpleCurve.GetPoint
	float v2x, v2y; pt(0.f, &v2x, &v2y);
	for (int i = 0; i <= steps; i++) {
		float v3x, v3y; pt((float)i / (float)steps, &v3x, &v3y);
		if (i != steps) { v3x += lgPseudoRange(seed, -2.f, 2.f); v3y += lgPseudoRange(seed, -2.f, 2.f); }
		lgTri(v, v2x - tx, v2y - ty, v3x - tx, v3y - ty, v3x, v3y, c, u, vv);
		lgTri(v, v2x - tx, v2y - ty, v3x, v3y, v2x, v2y, c, u, vv);
		v2x = v3x; v2y = v3y;
	}
}
static LgCol lgLerp(uint32_t a, uint32_t b, float t) { // Color.Lerp (bytes)
	auto ch = [&](int s) { float x = (float)((a >> s) & 255), y = (float)((b >> s) & 255); return (x + (y - x) * t) / 255.f; };
	return {ch(24), ch(16), ch(8), 1.f};
}

// OnBeforeRender: the bolts into the 160x160 target (the target is plat_rt 160 px wide = 320 game units: geometry is drawn doubled)
void lightningBeforeRender() {
	if (lr.list.empty()) return;
	if (lr.rt == -2) lr.rt = plat_rt_create(160, 160);
	if (lr.rt < 0) return;
	if (lgPixelSub == -2) lgPixelSub = findSub("util/pixel");
	if (lgPixelSub < 0) return;
	// GraphicsDevice.Clear(Color.Lerp(f7b262 * 0.1, White, Fade)): the premultiplied colour, stored as is
	float f = lr.fade, pr = 0xF7 / 255.f * 0.1f, pg = 0xB2 / 255.f * 0.1f, pb = 0x62 / 255.f * 0.1f, pa = 0.1f;
	float r = pr + (1.f - pr) * f, g = pg + (1.f - pg) * f, b = pb + (1.f - pb) * f, a = pa + (1.f - pa) * f;
	plat_rt_set(lr.rt); plat_rt_clear(((uint32_t)(r * 255.f) << 24) | ((uint32_t)(g * 255.f) << 16) | ((uint32_t)(b * 255.f) << 8) | (uint32_t)(a * 255.f));
	const Sub &px = subs[lgPixelSub]; float u = (float)px.x + 1.5f, vv = (float)px.y + 1.5f;
	std::vector<PVtx> &v = lr.verts; v.clear();
	for (LgBolt &bo : lr.bolts) { // Bolt.Render
		if (bo.flash > 0.f && !settings.DisableFlashes) { LgCol c = lgColor(0xFFFFFFFFu, bo.flash * 0.15f * bo.scale); lgQuad(v, 0, 0, 160, 0, 160, 160, 0, 160, u, vv, c.r, c.g, c.b, c.a); }
		if (bo.visible) for (size_t i = 0; i + 1 < bo.nx.size(); i += 2) lgDrawFat(v, bo.seed, bo.nx[i], bo.ny[i], bo.nx[i + 1], bo.ny[i + 1], bo.size * bo.scale, bo.gap, lgColor(bo.color, bo.alpha), u, vv);
	}
	for (PVtx &p : v) { p.x *= 2.f; p.y *= 2.f; }
	if (!v.empty()) plat_tris(px.page, v.data(), (int)v.size());
	plat_rt_set(-1);
}
// LightningRenderer.Render (Depth -1000100)
void lightningRender(float cx, float cy) {
	if (lr.list.empty()) return;
	if (lgPixelSub == -2) lgPixelSub = findSub("util/pixel");
	if (lr.rt >= 0) for (int idx : lr.list) { // each visible block samples the target at its own world position (PointWrap)
		const Ent &e = ents[idx]; if (!e.visible) continue;
		int bx = (int)e.fx, by = (int)e.fy, bw = e.d.w, bh = e.d.h;
		for (int y0 = by; y0 < by + bh;) { int sy = ((y0 % 160) + 160) % 160, sh = std::min(160 - sy, by + bh - y0);
			for (int x0 = bx; x0 < bx + bw;) { int sx = ((x0 % 160) + 160) % 160, sw = std::min(160 - sx, bx + bw - x0);
				plat_rt_draw_rect(lr.rt, (float)sx, (float)sy, (float)sw, (float)sh, (float)x0 - cx, (float)y0 - cy);
				x0 += sw; }
			y0 += sh; }
	}
	if (lr.edges.empty() || !lr.drawEdges || lgPixelSub < 0) return;
	const Sub &px = subs[lgPixelSub]; float u = (float)px.x + 1.5f, vv = (float)px.y + 1.5f;
	LgCol c0 = lgLerp(0xFCF579FFu, 0xFFFFFFFFu, lr.fade), c1 = lgLerp(0x8CF7E2FFu, 0xFFFFFFFFu, lr.fade);
	std::vector<PVtx> &v = lr.verts; v.clear(); uint32_t seed = lr.leapSeed;
	for (const LgEdge &ed : lr.edges) {
		if (!ed.visible) continue;
		const Ent &p = ents[ed.ent];
		lgDrawSimple(v, lr.edgeSeed, p.fx, p.fy, ed.ax, ed.ay, ed.bx, ed.by, c0, 1.f + lr.fade * 3.f, u, vv);
		lgDrawSimple(v, lr.edgeSeed + 1, p.fx, p.fy, ed.ax, ed.ay, ed.bx, ed.by, c1, 1.f + lr.fade * 3.f, u, vv);
		if (lgPseudoRand(seed) % 30 == 0) lgDrawBezier(v, lr.edgeSeed, p.fx, p.fy, ed.ax, ed.ay, ed.bx, ed.by, 24.f, 10, c1, u, vv);
	}
	for (PVtx &p : v) { p.x -= cx; p.y -= cy; }
	if (!v.empty()) plat_tris(px.page, v.data(), (int)v.size());
}
