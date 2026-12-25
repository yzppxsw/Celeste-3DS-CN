// level_render.cpp - level rendering: tile chunk cache, depth-ordered entity drawing.
// (Split out of game.cpp; ported from the decompiled Celeste 1.4.0.0 like the rest.)
// ------------------------------------------------------------------ rendering
// Tile chunk cache: the map tiles never change after loadMap, so each layer is drawn from 254x254 px chunks baked once into 256x256 render targets
// (1 px border of the neighbouring tiles, so the bilinear filter at the 1.25x scale sees no transparent seam). A layer uses the chunks only when every
// visible one is baked; until then (at most 2 bakes per frame) it is drawn tile by tile, exactly as before.
#include "game_internal.h"
TileChunk tcPool[TC_SLOTS]; int tcFrame = 0;
// Static tile chunks (plat_tiles_*): 16 x 16 tiles of one layer. h: -2 empty chunk, otherwise a platform handle.
static const int TV_TILES = 16, TV_SLOTS = 48;
struct TileVbo { int layer = -1, kx = 0, ky = 0, h = -1, used = 0; };
static TileVbo tvPool[TV_SLOTS]; static int tvClock = 0; static bool tvOff = false; // tvOff: this build / console has no tile buffers
static void tileVboFree() { for (TileVbo &c : tvPool) { if (c.h >= 0) plat_tiles_free(c.h); c = TileVbo(); } tvOff = false; }
void tileCacheInvalidate() { tileVboFree(); for (TileChunk &c : tcPool) { c.valid = false; c.empty = false; } }
void tileCacheFree() { tileVboFree(); plat_squads_reset(true); for (TileChunk &c : tcPool) { if (c.rt >= 0) plat_rt_free(c.rt); c = TileChunk(); } }
#ifdef __3DS__
static const float TILE_OVERLAP = 8.25f / 8.0f;
#endif
static void drawTilesDirect(int layer, float cx, float cy) {
	int tx0 = (int)floorf(cx / 8) - map.TX, ty0 = (int)floorf(cy / 8) - map.TY;
	float ox = floorf(cx), oy = floorf(cy);
#ifdef __3DS__
	const float ts = plat_zoomOn ? TILE_OVERLAP : 1.0f;
#endif
	for (int ty = ty0 - 1; ty <= ty0 + VIEW_H / 8 + 3; ty++) { // screen-fit shows 6 world px above / 7 below the 320x180 view (styExtraTop / Bottom): the rows covering them are drawn too, else the top strip pops in 8 px steps
		if (ty < 0 || ty >= map.H) continue;
		for (int tx = tx0; tx <= tx0 + VIEW_W / 8 + 1; tx++) {
			if (tx < 0 || tx >= map.W) continue;
			uint16_t v = map.layer(tx, ty, layer);
			if (v == 0xFFFF) continue;
			const Tile &t = map.tiles[v]; const Sub &s = subs[t.sub];
			drawCalls++;
#ifdef __3DS__
			plat_draw(s.page, s.x + t.tx * 8, s.y + t.ty * 8, 8, 8, (tx + map.TX) * 8 - ox, (ty + map.TY) * 8 - oy, 0, 0, ts, ts, 0); // the quad edges are snapped to whole screen pixels in plat_draw (identical shared edges: no gap, no double blend), so the old 0.25 px oversize is only kept while the zoom is on (no snapping then).  0.25 px oversize: the 1.25x scaled quads have fractional edges, and the GPU can leave hairline gaps between abutting ones (hardware report: seams between terrain blocks; UNVERIFIED on device). The UVs stay inside the tile, so nothing bleeds in from the atlas; the next tile overdraws the overlap
#else
			plat_draw(s.page, s.x + t.tx * 8, s.y + t.ty * 8, 8, 8, (tx + map.TX) * 8 - ox, (ty + map.TY) * 8 - oy, 0, 0, 1, 1, 0);
#endif
		}
	}
}
static TileVbo *tileVboGet(int layer, int kx, int ky) { // nullptr: not available
	TileVbo *lru = &tvPool[0];
	for (TileVbo &c : tvPool) { if (c.layer == layer && c.kx == kx && c.ky == ky) { c.used = ++tvClock; return &c; } if (c.used < lru->used) lru = &c; }
	static PTileQuad q[TV_TILES * TV_TILES]; int n = 0;
	for (int j = 0; j < TV_TILES; j++) { const int ty = ky * TV_TILES + j; if (ty < 0 || ty >= map.H) continue;
		for (int i = 0; i < TV_TILES; i++) { const int tx = kx * TV_TILES + i; if (tx < 0 || tx >= map.W) continue;
			const uint16_t v = map.layer(tx, ty, layer); if (v == 0xFFFF) continue;
			const Tile &t = map.tiles[v]; const Sub &s = subs[t.sub];
			q[n++] = {(int16_t)(i * 8), (int16_t)(j * 8), (uint16_t)s.page, (uint16_t)(s.x + t.tx * 8), (uint16_t)(s.y + t.ty * 8)}; } }
	int h = -2;
	if (n) { h = plat_tiles_create(q, n); if (h < 0) return nullptr; }
	if (lru->h >= 0) plat_tiles_free(lru->h);
	*lru = {layer, kx, ky, h, ++tvClock}; return lru;
}
[[maybe_unused]] static bool drawTilesVbo(int layer, float cx, float cy) { // false: nothing drawn, draw tile by tile
	if (tvOff || plat_zoomOn || clipOn) return false;
	const int tx0 = (int)floorf(cx / 8) - map.TX, ty0 = (int)floorf(cy / 8) - map.TY; const float ox = floorf(cx), oy = floorf(cy);
	const int xa = std::max(tx0, 0), xb = std::min(tx0 + VIEW_W / 8 + 1, map.W - 1), ya = std::max(ty0 - 1, 0), yb = std::min(ty0 + VIEW_H / 8 + 3, map.H - 1);
	if (xa > xb || ya > yb) return true;
	TileVbo *vis[24]; int n = 0;
	for (int ky = ya / TV_TILES; ky <= yb / TV_TILES; ky++) for (int kx = xa / TV_TILES; kx <= xb / TV_TILES; kx++) {
		if (n == 24) return false;
		TileVbo *c = tileVboGet(layer, kx, ky);
		if (!c) { static int fails = 0; if (++fails > 600) tvOff = true; return false; }
		if (c->h >= 0 && !plat_tiles_ready(c->h)) return false; // all or nothing: a layer is never half from each path
		vis[n++] = c;
	}
	for (int i = 0; i < n; i++) if (vis[i]->h >= 0) { plat_tiles_draw(vis[i]->h, (float)((vis[i]->kx * TV_TILES + map.TX) * 8) - ox, (float)((vis[i]->ky * TV_TILES + map.TY) * 8) - oy); drawCalls++; }
	return true;
}
static bool tileChunkBake(TileChunk &c) { // false: no render target available
	int px0 = c.kx * TC_SZ - 1, py0 = c.ky * TC_SZ - 1; // map-local px of the render target top-left (1 px border)
	int ta = std::max(0, (int)floorf(px0 / 8.f)), tb = std::min(map.W - 1, (int)floorf((px0 + 255) / 8.f));
	int tc = std::max(0, (int)floorf(py0 / 8.f)), td = std::min(map.H - 1, (int)floorf((py0 + 255) / 8.f));
	bool any = false; // tiles inside the chunk proper (not only its border)
	for (int ty = tc; ty <= td && !any; ty++) for (int tx = ta; tx <= tb; tx++)
		if (map.layer(tx, ty, c.layer) != 0xFFFF && tx * 8 + 8 > c.kx * TC_SZ && tx * 8 < (c.kx + 1) * TC_SZ && ty * 8 + 8 > c.ky * TC_SZ && ty * 8 < (c.ky + 1) * TC_SZ) { any = true; break; }
	c.empty = !any;
	if (c.empty) { c.valid = true; return true; }
	if (c.rt < 0) { c.rt = plat_rt_create(256, 256); plat_rt_unit(c.rt); } // the tiles are placed in texels
	if (c.rt < 0) return false;
	float a = plat_alpha; plat_alpha = 1.f;
	plat_rt_set(c.rt); plat_rt_clear(0x00000000);
	for (int ty = tc; ty <= td; ty++) for (int tx = ta; tx <= tb; tx++) {
		uint16_t v = map.layer(tx, ty, c.layer); if (v == 0xFFFF) continue;
		const Tile &t = map.tiles[v]; const Sub &s = subs[t.sub];
		plat_draw(s.page, s.x + t.tx * 8, s.y + t.ty * 8, 8, 8, (float)(tx * 8 - px0), (float)(ty * 8 - py0), 0, 0, 1, 1, 0);
	}
	plat_rt_set(-1); plat_alpha = a;
	c.valid = true; return true;
}
void drawTiles(int layer, float cx, float cy) {
#if defined(__3DS__) && !defined(USE_RT_CACHE)
#ifdef TILE_VBO
	if (drawTilesVbo(layer, cx, cy)) return;
#endif
	drawTilesDirect(layer, cx, cy); return; // the render-target chunk cache is host / emulator only until it is verified on a real GPU (build 177 drew garbled terrain on a New 2DS XL)
#endif
	if (clipOn) { drawTilesDirect(layer, cx, cy); return; } // a clipped draw (mirror reflections) keeps the per-tile path
	float ox = floorf(cx), oy = floorf(cy);
	int lx = (int)ox - map.TX * 8, ly = (int)oy - map.TY * 8; // map-local px of the view
	int kx0 = std::max(0, (int)floorf((float)lx / TC_SZ)), kx1 = std::min((map.W * 8 - 1) / TC_SZ, (int)floorf((float)(lx + VIEW_W - 1) / TC_SZ));
	int ky0 = std::max(0, (int)floorf((float)(ly - 6) / TC_SZ)), ky1 = std::min((map.H * 8 - 1) / TC_SZ, (int)floorf((float)(ly + VIEW_H + 6) / TC_SZ)); // incl. the screen-fit extra rows
	if (kx1 < kx0 || ky1 < ky0) return;
	TileChunk *need[TC_SLOTS]; int nNeed = 0; bool ready = true, noRt = false; int bakes = 0;
	for (int ky = ky0; ky <= ky1 && !noRt; ky++) for (int kx = kx0; kx <= kx1; kx++) {
		TileChunk *c = nullptr, *lru = nullptr;
		for (TileChunk &q : tcPool) { // the chunk slot, else the least recently used slot that this frame has not claimed
			if (q.valid && q.layer == layer && q.kx == kx && q.ky == ky) { c = &q; break; }
			if (q.used != tcFrame && (!lru || q.used < lru->used)) lru = &q;
		}
		if (!c) {
			if (!lru || nNeed >= TC_SLOTS) { noRt = true; break; }
			if (bakes >= TC_BAKES) { ready = false; continue; }
			c = lru; c->layer = layer; c->kx = kx; c->ky = ky; c->valid = false; bakes++;
			if (!tileChunkBake(*c)) { c->valid = false; noRt = true; break; }
		}
		c->used = tcFrame; if (nNeed < TC_SLOTS) need[nNeed++] = c;
	}
	if (noRt || !ready) { drawTilesDirect(layer, cx, cy); return; }
	plat_rt_draw_sub_begin();
	for (int i = 0; i < nNeed; i++) {
		const TileChunk &c = *need[i]; if (c.empty) continue;
		drawCalls++;
		plat_rt_draw_sub(c.rt, 1, 1, TC_SZ, TC_SZ, (float)(map.TX * 8 + c.kx * TC_SZ) - ox, (float)(map.TY * 8 + c.ky * TC_SZ) - oy);
	}
	plat_rt_draw_sub_end();
}

void drawDecals(const std::vector<Decal> &ds, float cx, float cy) {
	for (const Decal &d : ds) {
		if (d.hide) continue;
		if (d.fx >= 0 && decalFxDraw(d, cx, cy)) continue; // animated / banner / parallax / core swap decal (it culls for itself, after its own motion; a BloomPoint glows from off screen). A static decal goes straight to the cull
		const Sub &s = subs[d.sub];
		float x = d.x - cx, y = d.y - cy;
		if (x + s.w < 0 || y + s.h < 0 || x - s.w > VIEW_W || y - s.h > VIEW_H) continue;
		drawSub(d.sub, floorf(x), floorf(y), s.w / 2.0f, s.h / 2.0f, d.sx, d.sy);
	}
}

void drawEntTiles(const Ent &e, float cx, float cy) {
	int tw = e.w / 8;
	if (tw <= 0) return;
	size_t cells = (size_t)tw * (size_t)(e.h / 8); // a boss moving block appends its path nodes after the tile ids
	for (size_t k = 0; k < e.d.tiles.size() && k < cells; k++) {
		uint16_t v = e.d.tiles[k];
		if (v == 0xFFFF) continue;
		const Tile &t = map.tiles[v]; const Sub &s = subs[t.sub];
		drawCalls++;
		plat_draw(s.page, s.x + t.tx * 8, s.y + t.ty * 8, 8, 8, floorf((float)(e.x + (int)(k % (size_t)tw) * 8) - cx), floorf((float)(e.y + (int)(k / (size_t)tw) * 8) - cy), 0, 0, 1, 1, 0); // int math: a size_t term turned a negative e.y into a huge unsigned (blocks above y=0 were never visible)
	}
}

void drawLine(float x0, float y0, float x1, float y1, uint32_t c) { // 1px rake line (Draw.Line parity for the gondola cables)
	int n = (int)fmaxf(fabsf(x1 - x0), fabsf(y1 - y0));
	if (n <= 0) { rect(x0, y0, 1, 1, c); return; }
	if (clipOn) { // a clipped draw (mirror reflection) keeps the per-pixel path
		for (int i = 0; i <= n; i++) {
			float t = (float)i / (float)n;
			rect(floorf(x0 + (x1 - x0) * t), floorf(y0 + (y1 - y0) * t), 1, 1, c);
		}
		return;
	}
	// the n + 1 one-pixel steps go through plat_rects: for an opaque colour exactly the pixels n + 1 plat_rect calls draw, as the union of the snapped pixels (a shallow line becomes a few runs)
	static std::vector<float> buf; buf.clear();
	for (int i = 0; i <= n; i++) {
		float t = (float)i / (float)n;
		buf.push_back(floorf(x0 + (x1 - x0) * t)); buf.push_back(floorf(y0 + (y1 - y0) * t)); buf.push_back(1.f); buf.push_back(1.f);
	}
	drawCalls += plat_rects(buf.data(), n + 1, c);
}

// MovingPlatformLine (Depth 9001: above the bg tiles, under the bg decals): a 3-pixel-wide track from the platform's start to its node, Draw.Line x4
static void movingPlatformLineDraw(float x0, float y0, float x1, float y1, uint32_t c) { // Draw.Line: a 1px-thick rect from a to b; horizontal / vertical lines are the only ones the maps use
	if (y0 == y1) rect(floorf(fminf(x0, x1)), floorf(y0), fabsf(x1 - x0), 1, c);
	else if (x0 == x1) rect(floorf(x0), floorf(fminf(y0, y1)), 1, fabsf(y1 - y0), c);
	else drawLine(floorf(x0), floorf(y0), floorf(x1), floorf(y1), c);
}
void movingPlatformLinesRender(float cx, float cy) {
	for (const Ent &e : ents) {
		if (e.type == E_SINKING && !e.removed && curRoom >= 0 && curRoom < (int)map.rooms.size()) { // SinkingPlatformLine (Depth 9001): the rail from the platform's start to the bottom of the level
			const Room &rm = map.rooms[(size_t)curRoom];
			float lx = (float)e.x + e.w * 0.5f - cx, ly = (float)e.startY + 2.5f - cy; // Position + (Width / 2, Height / 2) of the 5-high JumpThru
			float hh = (float)rm.bottom() - (float)rm.top() - ((float)e.startY + 2.5f - (float)rm.top());
			rect(floorf(lx - 1.f), floorf(ly), 3.f, hh, 0x2A1923FFu); rect(floorf(lx), floorf(ly + 1.f), 1.f, hh, 0x160B12FFu); // lineEdgeColor / lineInnerColor
			continue;
		}
		if (e.type != E_MOVINGPLAT || e.removed) continue;
		bool ch4 = mapNames[mapIndex][0] == '4'; // Session.Area.ID == 4
		uint32_t edge = ch4 ? 0xA4464AFFu : 0x2A1923FFu, inner = ch4 ? 0x86354EFFu : 0x160B12FFu; // Calc.HexToColor
		float ox = e.w * 0.5f, oy = (5.f + 4.f) * 0.5f; // new Vector2(Width, Height + 4) / 2 (a JumpThru is 5 high)
		float px = e.startX + ox - cx, py = e.startY + oy - cy, ex = e.d.nx + ox - cx, ey = e.d.ny + oy - cy;
		float dx = ex - px, dy = ey - py, len = sqrtf(dx * dx + dy * dy);
		if (len == 0.f) continue; // SafeNormalize: zero
		float vx = dx / len, vy = dy / len, wx = -vy, wy = vx; // val, val2 = (-val.Y, val.X)
		movingPlatformLineDraw(px - vx - wx, py - vy - wy, ex + vx - wx, ey + vy - wy, edge);
		movingPlatformLineDraw(px - vx, py - vy, ex + vx, ey + vy, edge);
		movingPlatformLineDraw(px - vx + wx, py - vy + wy, ex + vx + wx, ey + vy + wy, edge);
		movingPlatformLineDraw(px, py, ex, ey, inner);
	}
}

// Spikes.Added / Render: spikeType = AreaData.Spike (ch4 cliffside, ch6 reflection, ch7 outline, else default) unless the placement overrides it (d.flags: 1 tentacles, 2 cliffside);
// every 8 px a random frame of danger/spikes/<type>_<dir>NN (a position hash instead of Calc.Random). Tentacles are sprites (entities/render_special_blocks.cpp).
static int spikeTypeOf(const Ent &e) { int ty = e.d.flags & 3; if (ty) return ty == 1 ? 1 : 5; char a = mapNames[mapIndex][0]; return a == '4' ? 2 : a == '6' ? 3 : a == '7' ? 4 : 0; } // 0 default, 1 tentacles, 2 cliffside(area), 3 reflection, 4 outline, 5 cliffside(override)
static int spikeTypeSub(int ty, int dir, int pick) { // cached per atlas load: frames of danger/spikes/<name>_<dir>NN
	static int cacheCount = -1; static std::vector<int> fr[6][4];
	if (cacheCount != (int)subs.size()) {
		cacheCount = (int)subs.size();
		static const char *nm[6] = {"default", "", "cliffside", "reflection", "outline", "cliffside"}; static const char *dn[4] = {"up", "down", "left", "right"};
		for (int t = 0; t < 6; t++) for (int d = 0; d < 4; d++) { fr[t][d].clear(); if (!nm[t][0]) continue; for (int i = 0; i < 8; i++) { char b[64]; snprintf(b, sizeof b, "danger/spikes/%s_%s%02d", nm[t], dn[d], i); int s = findSub(b); if (s >= 0) fr[t][d].push_back(s); } }
	}
	const std::vector<int> &v = fr[ty][dir]; if (v.empty()) return -1;
	return v[(size_t)(pick & 0x7fffffff) % v.size()];
}
// ZipMover.Render (depth -9999, the front pass) and ZipMoverPathRenderer.Render (depth 5000, the back pass: rope, teeth, the two cogs, the black border).
// The Shake of StartShaking is not modelled by the port's solids, so the block is drawn at its position.
static float zipMod(float x, float m) { return fmodf(fmodf(x, m) + m, m); }
static void zipDrawCogs(const Ent &e, float cx, float cy, float offY, bool shadow) {
	float fx = (float)e.startX + (float)e.w / 2.f - cx, fy = (float)e.startY + (float)e.h / 2.f - cy, tx = (float)e.d.nx + (float)e.w / 2.f - cx, ty = (float)e.d.ny + (float)e.h / 2.f - cy;
	float dx = tx - fx, dy = ty - fy, len = sqrtf(dx * dx + dy * dy);
	float ux = len > 0.f ? dx / len : 0.f, uy = len > 0.f ? dy / len : 0.f; // (to - from).SafeNormalize()
	float px = -uy, py = ux; // Perpendicular()
	float v2x = px * 3.f, v2y = py * 3.f, v3x = -px * 4.f, v3y = -py * 4.f;
	uint32_t rope = shadow ? 0x000000FFu : 0x663931FFu, ropeLight = shadow ? 0x000000FFu : 0x9B6157FFu;
	movingPlatformLineDraw(fx + v2x, fy + v2y + offY, tx + v2x, ty + v2y + offY, rope);
	movingPlatformLineDraw(fx + v3x, fy + v3y + offY, tx + v3x, ty + v3y + offY, rope);
	float num = 4.f - fmodf(e.pct * PC_PI * 8.f, 4.f);
	while (num < len) {
		float ax = fx + v2x + px + ux * num, ay = fy + v2y + py + uy * num, bx = tx + v3x - ux * num, by = ty + v3y - uy * num;
		movingPlatformLineDraw(ax, ay + offY, ax + ux * 2.f, ay + uy * 2.f + offY, ropeLight);
		movingPlatformLineDraw(bx, by + offY, bx - ux * 2.f, by - uy * 2.f + offY, ropeLight);
		num += 4.f;
	}
	int cog = (e.d.flags & 1) ? findSub("objects/zipmover/moon/cog") : texSub[T_ZIPCOG]; // ZipMoverPathRenderer: the moon theme's cog
	if (cog >= 0) { float rot = e.pct * PC_PI * 2.f, ow = subs[cog].w / 2.0f, oh = subs[cog].h / 2.0f; uint32_t tint = shadow ? 0x000000FFu : 0u; drawSubRot(cog, fx, fy + offY, ow, oh, 1, 1, rot, tint); drawSubRot(cog, tx, ty + offY, ow, oh, 1, 1, rot, tint); }
}
static void zipMoverRender(const Ent &e, float cx, float cy, bool front) {
	float x = floorf(e.x - cx), y = floorf(e.y - cy);
	if (!front) { // ZipMoverPathRenderer
		zipDrawCogs(e, cx, cy, 1.f, true);
		zipDrawCogs(e, cx, cy, 0.f, false);
		if (!(e.d.flags & 1)) rect(x - 1, y - 1, (float)e.w + 2, (float)e.h + 2, 0x000000FF); // drawBlackBorder (the Normal theme)
		return;
	}
	rect(x + 1, y + 1, (float)e.w - 2, (float)e.h - 2, 0x000000FF);
	static int innerT[2][12], lightT[2][4]; static bool init = false;
	if (!init) { init = true; for (int m = 0; m < 2; m++) { for (int i = 0; i < 12; i++) { char n[56]; snprintf(n, sizeof n, "objects/zipmover/%sinnercog%02d", m ? "moon/" : "", i); innerT[m][i] = findSub(n); } for (int i = 0; i < 4; i++) { char n[56]; snprintf(n, sizeof n, "objects/zipmover/%slight%02d", m ? "moon/" : "", i); lightT[m][i] = findSub(n); } } }
	const int moon = e.d.flags & 1; int *inner = innerT[moon], *light = lightT[moon];
	const int zblock = moon ? findSub("objects/zipmover/moon/block") : texSub[T_ZIPBLOCK];
	int count = 0; while (count < 12 && inner[count] >= 0) count++;
	if (count > 0) {
		int num = 1; float num2 = 0.f;
		for (int i = 4; (float)i <= (float)e.h - 4.f; i += 8) {
			int num3 = num;
			for (int j = 4; (float)j <= (float)e.w - 4.f; j += 8) {
				int index = (int)(zipMod((num2 + (float)num * e.pct * PC_PI * 4.f) / (PC_PI / 2.f), 1.f) * (float)count); if (index >= count) index = count - 1;
				const Sub &u = subs[inner[index]];
				int rx = 0, ry = 0, rw = u.w, rh = u.h; float zx = 0.f, zy = 0.f;
				if (j <= 4) { zx = 2.f; rx = 2; rw -= 2; } else if ((float)j >= (float)e.w - 4.f) { zx = -2.f; rw -= 2; }
				if (i <= 4) { zy = 2.f; ry = 2; rh -= 2; } else if ((float)i >= (float)e.h - 4.f) { zy = -2.f; rh -= 2; }
				// DrawCentered of the cropped sub-rect on (j, i) + zero; the crop is clipped to the packed box
				float dx = ceilf(x + (float)j + zx - (float)rw / 2.f - 0.5f), dy = ceilf(y + (float)i + zy - (float)rh / 2.f - 0.5f);
				int sx0 = std::max(rx, u.tx), sx1 = std::min(rx + rw, u.tx + u.tw), sy0 = std::max(ry, u.ty), sy1 = std::min(ry + rh, u.ty + u.th);
				if (sx1 > sx0 && sy1 > sy0) {
					plat_alpha = num < 0 ? 0.5f : 1.f; drawCalls++;
					plat_draw(u.page, u.x + sx0 - u.tx, u.y + sy0 - u.ty, sx1 - sx0, sy1 - sy0, dx + (float)(sx0 - rx), dy + (float)(sy0 - ry), 0, 0, 1, 1, 0);
					plat_alpha = 1.f;
				}
				num = -num; num2 += PC_PI / 3.f;
			}
			if (num3 == num) num = -num;
		}
	}
	int tw = e.w / 8, th = e.h / 8;
	for (int i = 0; i < tw; i++)
		for (int j = 0; j < th; j++) {
			int a = i == 0 ? 0 : (i == tw - 1 ? 2 : 1), b = j == 0 ? 0 : (j == th - 1 ? 2 : 1);
			if (a != 1 || b != 1) drawSubRect(zblock, a * 8, b * 8, 8, 8, x + i * 8, y + j * 8);
		}
	int fr = e.counter > 0 ? e.counter : 1; // streetlight frame: 1 idle, 3 pulling, 2 returning
	int ls = light[fr] >= 0 ? light[fr] : texSub[fr == 1 ? T_ZIPLIGHT1 : T_ZIPLIGHT0];
	if (ls >= 0) drawSub(ls, x + e.w / 2.0f - subs[ls].w / 2.0f, y, 0, 0);
	bloomAdd(e.x + e.w / 2.f, e.y + (float)(fr * 3), 1.f, 6.f); // BloomPoint(1, 6) at (Width / 2, streetlight frame * 3)
}
// ---- SpeedRing.cs (pooled Entity, Depth 0): a ring of 16 segments around Position, radius Lerp(4, 14, lerp) squashed along `normal` (Lerp(r, r / 2, |dot|)), drawn white * Lerp(0.6, 0, lerp);
// lerp += 3 / s, Position += normal * 10 / s, gone at lerp >= 1. Spawned by the summit launch (every 0.2 s, up) and the AscendManager launch (every 16 px). The original rasterises into a 512x512 target; the segments are drawn directly here.
std::vector<SpeedRingFx> speedRings;
void speedRingSpawn(float x, float y, float angle) { speedRings.push_back({x, y, cosf(angle), sinf(angle), 0.f}); }
void speedRingsUpdate() { for (size_t i = 0; i < speedRings.size();) { SpeedRingFx &r = speedRings[i]; r.lerp += 3.f * DT; r.x += r.nx * 10.f * DT; r.y += r.ny * 10.f * DT; if (r.lerp >= 1.f) { speedRings.erase(speedRings.begin() + (long)i); continue; } i++; } }
void speedRingsRender(float cx, float cy) {
	for (const SpeedRingFx &r : speedRings) {
		float maxR = 4.f + (14.f - 4.f) * r.lerp, a = 0.6f * (1.f - r.lerp); if (a <= 0.f) continue;
		auto vec = [&](float rad, float *vx, float *vy) { float dx = cosf(rad), dy = sinf(rad), d = fabsf(dx * r.nx + dy * r.ny), rr = maxR + (maxR * 0.5f - maxR) * d; *vx = dx * rr; *vy = dy * rr; };
		float px, py; vec(0.f, &px, &py); plat_alpha = a;
		for (int i = 1; i <= 8; i++) {
			float qx, qy; vec((float)i * (PC_PI / 8.f), &qx, &qy);
			movingPlatformLineDraw(r.x + px - cx, r.y + py - cy, r.x + qx - cx, r.y + qy - cy, 0xFFFFFFFFu); movingPlatformLineDraw(r.x - px - cx, r.y - py - cy, r.x - qx - cx, r.y - qy - cy, 0xFFFFFFFFu);
			px = qx; py = qy;
		}
		plat_alpha = 1.f;
	}
}
// sc: the images of spikes on a cassette block (Spikes.SetOrigins: they scale around the block group's origin gx, gy with its Wiggler) and their Color
struct SpikeScale { float gx, gy, sx, sy; uint32_t tint; };
static void spikeDraw(const Ent &e, float cx, float cy, float x, float y, const SpikeScale *sc = nullptr) {
	int dir = e.type - E_SPIKEU, ty = spikeTypeOf(e);
	if (ty == 1) { tentacleSpikeDraw(e, cx, cy); return; }
	int count = (dir < 2 ? e.w : e.h) / 8;
	for (int j = 0; j < count; j++) {
		int sub = ty ? spikeTypeSub(ty, dir, (e.x * 73856093) ^ (e.y * 19349663) ^ (j * 83492791) ^ (j << 7)) : -1;
		if (sub < 0) sub = spikeSub[dir];
		if (sub < 0) return;
		const Sub &u = subs[sub];
		float px = x, py = y, ox, oy;
		if (dir == 0) { px += (j + 0.5f) * 8; py += 1; ox = u.w * 0.5f; oy = (float)u.h; }
		else if (dir == 1) { px += (j + 0.5f) * 8; py -= 1; ox = u.w * 0.5f; oy = 0; }
		else if (dir == 3) { py += (j + 0.5f) * 8; px -= 1; ox = 0; oy = u.h * 0.5f; }
		else { py += (j + 0.5f) * 8; px += 1; ox = (float)u.w; oy = u.h * 0.5f; }
		if (sc) drawSub(sub, sc->gx + (px - sc->gx) * sc->sx, sc->gy + (py - sc->gy) * sc->sy, ox, oy, sc->sx, sc->sy, sc->tint);
		else drawSub(sub, px, py, ox, oy);
	}
}
// A spike or spring riding a cassette block is drawn with that block (Depth = block.Depth + 1), not in its own pass
static bool onCassette(const Ent &e) { return e.attached >= 0 && (size_t)e.attached < ents.size() && ents[(size_t)e.attached].type == E_CASSETTE; }
// CassetteBlock's lower layers for one pass (front = the enabled blocks, as cassetteBlockDraw): every BoxSide (Depth + 5), then every static mover (Depth + 1).
// Awake: Spikes take the block colour / the disabled colour (colour * 667da5), a disabled Spring too. UpdateVisualState: only Spikes take the Wiggler scale, Springs do not.
// (Tentacle spikes keep their own drawing: no game map puts them on a cassette block.)
void cassettePassDraw(float cx, float cy, bool front) {
	for (const Ent &e : ents) if (e.type == E_CASSETTE && !e.removed && e.visible && e.collidable == front) cassetteSideDraw(e, cx, cy);
	for (const Ent &e : ents) {
		if (e.removed || !e.visible || !onCassette(e)) continue;
		const Ent &b = ents[(size_t)e.attached];
		if (b.removed || b.collidable != front) continue;
		float x = floorf((float)e.x - cx), y = floorf((float)e.y - cy);
		if (x > VIEW_W + 24 + drawCullPad || y > VIEW_H + 24 + drawCullPad || x + e.w < -24 - drawCullPad || y + e.h < -24 - drawCullPad) continue;
		const uint32_t col = cassetteColor(b), dis = cassetteDisabledColor(col);
		if (e.type >= E_SPIKEU && e.type <= E_SPIKER) {
			if (spikeTypeOf(e) == 1) { tentacleSpikeDraw(e, cx, cy); continue; }
			const float wig = casWiggle(b);
			SpikeScale sc{x, y, 1.f, 1.f, b.collidable ? col : dis};
			if (wig != 0.f && b.aux >= 0 && (size_t)b.aux < casBlks.size()) {
				const CasBlk &c = casBlks[(size_t)b.aux];
				sc.gx = floorf((float)b.x - cx) + c.lx; sc.gy = floorf((float)b.y - cy) + c.ly;
				sc.sx = 1.f + wig * 0.05f * c.wsx; sc.sy = 1.f + wig * 0.15f * c.wsy;
			}
			plat_tint_mode(true);
			spikeDraw(e, cx, cy, x, y, &sc);
			plat_tint_mode(false);
		} else springSpriteDraw(e, cx, cy, b.collidable ? 0u : dis);
	}
}
int drawCullPad = 0; // extra off-view margin while the mirror sources are drawn (mirror.cpp: the MirrorSources target is 32 px larger on every side)
// entities that are never culled by their extents (the comments of the old chain: deco line entities, parallax / moving / fx-position entities)
static inline bool entNoCull(int t) {
	switch (t) {
	case E_ZIPMOVER:
	case E_WIRE:
	case E_COBWEB:
	case E_CLOTHESLINE:
	case E_CLIFFFLAG:
	case E_CLIFFSIDEFLAG:
	case E_BIGWATERFALL:
	case E_FLUTTERBIRD:
	case E_FLOATING_DEBRIS:
	case E_WAVEDASHMACHINE:
	case E_GLIDER:
	case E_PUFFER:
	case E_FLINGBIRD:
	case E_FLINGBIRDINTRO:
	case E_BIRDPATH:
	case E_MOONCREATURE:
	case E_BIRD:
	case E_BIRDGEM:
	case E_SNOWBALL:
	case E_ANGRYOSHIRO:
	case E_PORTAL:
		return true;
	default: return false;
	}
}
void drawEntity(const Ent &e, float cx, float cy, bool front) {
	if (e.removed || (!e.visible && e.type != E_MOVEBLOCK)) return; // MoveBlock.Border keeps drawing the black outline while the block regrows
	float x = floorf(e.x - cx), y = floorf(e.y - cy);
	// deco line entities (cobweb/wire/flaglines) draw from one anchor to a far node, the big waterfall
	// parallaxes its render X off the entity, and the birds/debris move (or parallax-shift) away from
	// their load position, so their extents cannot be bounded by e.x + e.w
	if (!entNoCull(e.type) && (x > VIEW_W + 8 + drawCullPad || y > VIEW_H + 8 + drawCullPad || x + e.w < -16 - drawCullPad || y + e.h < -16 - drawCullPad)) return;
	switch (e.type) {
	case E_SPIKEU: case E_SPIKED: case E_SPIKEL: case E_SPIKER:
		if (front && !onCassette(e)) spikeDraw(e, cx, cy, x, y);
		break;
	case E_MOVINGPLAT: case E_SINKING: {
		if (front) return;
		// MovingPlatform/SinkingPlatform.Render: end caps, tiled middle, centre ornament (Golden Ridge, and the Summit's e-rooms, use the cliffside wood)
		int tex = texSub[(mapIndex == 4 || (mapIndex == 7 && map.rooms[curRoom].name[0] == 'e')) && texSub[T_WOODCLIFF] >= 0 ? T_WOODCLIFF : T_WOOD];
		if (tex < 0) { rect(x, y, (float)e.w, 5, 0x9A6A3AFF); break; }
		drawSubRect(tex, 0, 0, 8, 8, x, y);
		for (int i = 8; i < e.w - 8; i += 8) drawSubRect(tex, 8, 0, 8, 8, x + i, y);
		drawSubRect(tex, 24, 0, 8, 8, x + e.w - 8, y);
		drawSubRect(tex, 16, 0, 8, 8, x + e.w / 2 - 4, y);
		break;
	}
	case E_GONDOLA: if (!front) gondolaDrawBack(e, cx, cy); break; // the car itself is gondolaDrawFront (depth -10500)
	case E_JUMPTHRU:
		if (front) return;
		jumpThruDraw(e, cx, cy);
		break;
	case E_ZIPMOVER: zipMoverRender(e, cx, cy, front); break;
	case E_CRUMBLE:
		if (front) return;
		crumbleRender(const_cast<Ent &>(e), x, y);
		break;
	case E_FALLING: case E_DASHBLOCK: case E_FAKEWALL: case E_CRUMBLEWALL:
		if (front != (e.type != E_FALLING)) return;
		drawEntTiles(e, cx, cy);
		break;
	case E_BOSSFALLINGBLOCK: case E_BOSSMOVINGBLOCK: // 6A: tiletype 'g' boxes (back pass, like FallingBlock)
		if (front) return;
		drawEntTiles(e, cx, cy);
		break;
	case E_SPRING: case E_SPRINGL: case E_SPRINGR:
		if (!front && !onCassette(e)) springSpriteDraw(e, cx, cy, 0u);
		break;
	case E_BOUNCEBLOCK: bounceDraw(e, cx, cy, front); break;
	case E_CRUSHBLOCK: crushDraw(e, cx, cy, front); break;
	case E_BADELINEBOOST: badelineBoostDraw(e, cx, cy, front); break;
	case E_REFILL:
		if (front) return;
		if (e.visible) lightingAdd((float)e.x, (float)e.y, 0xFFFFFFFFu, e.lightAlpha, 16.f, 48.f); // VertexLight(White, 1, 16, 48)
		bloomAdd((float)e.x, (float)e.y + (e.sg >= 0 ? entSprs[(size_t)e.sg].py : 0.f), e.lightAlpha * 0.8f, 16.f); // BloomPoint(0.8, 16), Y = sine * 2
		if (refillSpriteDraw(e, cx, cy)) break;
		{ int s = texSub[e.collidable ? T_REFILL : T_REFILLOUT]; if (s >= 0) drawSub(s, x, y, subs[s].w / 2.0f, subs[s].h / 2.0f); }
		break;
	case E_BERRY: case E_GOLDBERRY:
		if (front || !e.visible) return;
		berryLight(1000 + (int)(&e - &ents[0]), (float)e.x, (float)e.y, e.type == E_GOLDBERRY || (e.d.flags & 2) != 0 || checkStrawberry((uint32_t)(e.roomIdx << 16 | e.entIdx)));
		if (drawBerryWorld(1000 + (int)(&e - &ents[0]), x, y, 1.f, checkStrawberry((uint32_t)(e.roomIdx << 16 | e.entIdx)), e.type == E_GOLDBERRY, (e.d.flags & 1) != 0, false, 0.f, 0.f, e.type == E_BERRY && (e.d.flags & 2) != 0)) break;
		if (texSub[T_BERRY] >= 0) drawSub(texSub[T_BERRY], x, y, subs[texSub[T_BERRY]].w / 2.0f, subs[texSub[T_BERRY]].h / 2.0f);
		break;
	default: drawNewEntity(e, cx, cy, front); break;
	}
}
