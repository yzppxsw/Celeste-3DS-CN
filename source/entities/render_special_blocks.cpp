// entities/render_special_blocks.cpp - DreamBlock / CassetteBlock / ClutterBlock / SeekerBarrier renders (audit 2026-10-30, batch 2c). Included from objects.cpp after entities/render_blocks.cpp.
#include "game_internal.h"

// Draw.Line(start, end, color) = LineAngle(start, Calc.Angle(start, end), Distance, color) = SpriteBatch.Draw(pixel, start, clip, color, angle, origin (0, 0), scale (length, 1)):
// a 1 px tall quad rotated by the angle (x axis -> (cos, sin), y axis -> (-sin, cos)), point sampled from a solid white texel. The GPU fills the pixels whose centres lie inside the quad
// (left / top edges inclusive); the same coverage test is run here per scanline and each run of covered pixels is one rect.
static void e4Line(float x0, float y0, float x1, float y1, uint32_t col) {
	float dx = x1 - x0, dy = y1 - y0, len = sqrtf(dx * dx + dy * dy);
	if (len <= 0.f) return; // scale (0, 1): nothing is covered
	// a line whose box (the quad is 1 px thick) lies wholly outside the screen draws nothing (the same margins decoLineStep uses; not while the view zoom is on, it can pull far-away pixels in)
	if (!plat_zoomOn && (fmaxf(x0, x1) + 2.f < -16.f || fminf(x0, x1) - 2.f > (float)VIEW_W + 16.f || fmaxf(y0, y1) + 2.f < -16.f || fminf(y0, y1) - 2.f > 192.f + 16.f)) return;
	float ang = atan2f(dy, dx); // (after the cull: the trig is not paid for lines that draw nothing)
	float ux = cosf(ang), uy = sinf(ang), vx = -uy, vy = ux;
	static std::vector<float> runs; if (!clipOn) runs.clear(); // clipOn (mirror reflection): keep one rect() per run, which clips
	float cxs[4] = {x0, x0 + ux * len, x0 + ux * len + vx, x0 + vx}, cys[4] = {y0, y0 + uy * len, y0 + uy * len + vy, y0 + vy};
	float mnx = cxs[0], mxx = cxs[0], mny = cys[0], mxy = cys[0];
	for (int k = 1; k < 4; k++) { mnx = fminf(mnx, cxs[k]); mxx = fmaxf(mxx, cxs[k]); mny = fminf(mny, cys[k]); mxy = fmaxf(mxy, cys[k]); }
	for (int j = (int)floorf(mny); j <= (int)ceilf(mxy); j++) {
		int runStart = 0; bool inRun = false;
		for (int i = (int)floorf(mnx); i <= (int)ceilf(mxx) + 1; i++) {
			float px = (float)i + 0.5f - x0, py = (float)j + 0.5f - y0, t = px * ux + py * uy, s = px * vx + py * vy;
			bool in = i <= (int)ceilf(mxx) && t >= 0.f && t < len && s >= 0.f && s < 1.f;
			if (in && !inRun) { inRun = true; runStart = i; }
			else if (!in && inRun) { inRun = false; if (clipOn) rect((float)runStart, (float)j, (float)(i - runStart), 1.f, col); else { runs.push_back((float)runStart); runs.push_back((float)j); runs.push_back((float)(i - runStart)); runs.push_back(1.f); } }
		}
	}
	if (!clipOn && !runs.empty()) drawCalls += plat_rects(runs.data(), (int)(runs.size() / 4), col); // opaque: the union of the snapped pixels (a near-vertical line becomes a few tall rects instead of one per row)
}
static uint32_t e4Lerp(uint32_t a, uint32_t b, float t) { uint32_t o = 0; for (int s = 24; s >= 0; s -= 8) { float ca = (float)((a >> s) & 255), cb = (float)((b >> s) & 255); o |= (uint32_t)(ca + (cb - ca) * t) << s; } return o; }
static float e4Amp(float seed, float index) { return (sinf(seed + index / 16.f + sinf(seed * 2.f + index / 32.f) * 6.2831855f) + 1.f) * 1.5f; } // DreamBlock.LineAmplitude
static void e4Wobble(float fx, float fy, float tx, float ty, float off, float from, float to, float ease, uint32_t line, uint32_t back) { // DreamBlock.WobbleLine
	float len = sqrtf((fx - tx) * (fx - tx) + (fy - ty) * (fy - ty)), ux = (tx - fx) / len, uy = (ty - fy) / len, px = uy, py = -ux, prev = 0.f;
	for (int i = 2; (float)i < len - 2.f; i += 16) {
		float a = e4Amp(from + off, (float)i), b = e4Amp(to + off, (float)i), amp = a + (b - a) * ease;
		if ((float)(i + 16) >= len) amp = 0.f;
		float seg = fminf(16.f, len - 2.f - (float)i);
		float sx = fx + ux * (float)i + px * prev, sy = fy + uy * (float)i + py * prev, ex = fx + ux * ((float)i + seg) + px * amp, ey = fy + uy * ((float)i + seg) + py * amp;
		e4Line(sx - px, sy - py, ex - px, ey - py, back); e4Line(sx - px * 2.f, sy - py * 2.f, ex - px * 2.f, ey - py * 2.f, back); e4Line(sx, sy, ex, ey, line);
		prev = amp;
	}
}
// ---- DreamBlock (Render / Update / Setup / Activate), ported from the decompile. Calc.Random is time-seeded in the game, so each block draws from its own fixed-seed DotNetRandom with the ORIGINAL call
// order: ctor fields wobbleFrom / wobbleTo = NextFloat(2 PI); Setup() per particle: Position (NextFloat(Width), NextFloat(Height)), Layer = Choose(0,1,1,2,2,2), TimeOffset = NextFloat(),
// Color = Choose(3 hex colours of the layer) while the player has the dream dash (else LightGray * (0.5 + Layer / 2 * 0.5)). Setup() runs again when the dash is granted (ActivateNoRoutine).
// The Activate() visuals (Shaker, whiteFill / whiteHeight) are driven by the CS02_Mirror coroutine on the first DreamBlock (cutscenes/ch0_ch2.cpp) through the dbAct* globals below.
// Draw.Line is the exact rotated-quad coverage (e4Line). FootstepRipple / the dream-dash displacement bursts are DisplacementRenderer.Burst with WorldClipCollider (game.cpp / distort.cpp; the pass itself is
// the cosmetic Distort switch). LightOcclude is attached / removed like the original (AdState.flagB) but there is no LightingRenderer shadow pass in the port to read it (lighting.cpp).
// The only deviation left: the star layout / wobble seeds come from a fixed-seed DotNetRandom (Calc.Random is time-seeded in the game, so no layout can be reproduced bit for bit).
int dbActEnt = -1;            // the ents index of the DreamBlock whose Activate() is running (-1: none)
bool dbActOn = false;         // that block's playerHasDreamDash once ActivateNoRoutine ran
float dbWhiteFill = 0.f, dbWhiteHeight = 1.f, dbShakeX = 0.f, dbShakeY = 0.f; // DreamBlock.whiteFill / whiteHeight / shake of the activating block
void dbActivateReset() { dbActEnt = -1; dbActOn = false; dbWhiteFill = 0.f; dbWhiteHeight = 1.f; dbShakeX = dbShakeY = 0.f; }
static void dreamSetup(AdState &a, DotNetRandom &rnd, float w, float h, bool dash) { // DreamBlock.Setup
	static const uint32_t cl0[3] = {0xFFEF11FF, 0xFF00D0FF, 0x08A310FF}, cl1[3] = {0x5FCDE4FF, 0x7FB25EFF, 0xE0564CFF}, cl2[3] = {0x5B6EE1FF, 0xCC3B3BFF, 0x7DAA64FF};
	static const int lay[6] = {0, 1, 1, 2, 2, 2};
	int n = (int)(w / 8.f * (h / 8.f) * 0.7f);
	a.dpart.assign((size_t)n * 5, 0u);
	for (int i = 0; i < n; i++) {
		float px = rnd.nextFloat(w), py = rnd.nextFloat(h); int layer = lay[rnd.next(6)]; float to = rnd.nextFloat();
		float f = 0.5f + (float)layer / 2.f * 0.5f;
		uint32_t col = 0xD3D3D300u | (uint32_t)(int)(255.f * f); // Color.LightGray * f: the sprite is premultiplied, so f scales the alpha (the straight-alpha tint carries the grey unscaled)
		if (dash) col = layer == 0 ? cl0[rnd.next(3)] : layer == 1 ? cl1[rnd.next(3)] : cl2[rnd.next(3)];
		uint32_t *o = &a.dpart[(size_t)i * 5]; memcpy(&o[0], &px, 4); memcpy(&o[1], &py, 4); o[2] = (uint32_t)layer; memcpy(&o[3], &to, 4); o[4] = col;
	}
}
void dreamDraw(const Ent &e, float cx, float cy, bool front) {
	if (front) return;
	bool fresh; AdState &a = adGet(e, &fresh);
	int self = (int)(&e - &ents[0]);
	bool on = invDreamDash || (self == dbActEnt && dbActOn); // playerHasDreamDash
	float w = (float)e.w, h = (float)e.h;
	if (fresh) { a.mark = e3Hash(e.x, e.y, 77) | 1; a.rnd.init(a.mark); a.c[0] = a.rnd.nextFloat(6.2831855f); a.c[1] = a.rnd.nextFloat(6.2831855f); a.f1 = 0.f; a.f0 = 0.f; a.flagA = on; dreamSetup(a, a.rnd, w, h, on); }
	if (fresh) a.flagB = !on; // Added: if (!playerHasDreamDash) Add(occlude = new LightOcclude())
	if (a.flagA != on) { a.flagA = on; a.flagB = false; dreamSetup(a, a.rnd, w, h, on); } // ActivateNoRoutine: Setup() again with the dash colours, Remove(occlude)
	if (adTick(a) && on) { // Update
		a.f0 += 6.f * DT; a.f1 += DT * 2.f;
		if (a.f1 > 1.f) { a.f1 = 0.f; a.c[0] = a.c[1]; a.c[1] = a.rnd.nextFloat(6.2831855f); }
	}
	float whiteFill = self == dbActEnt ? dbWhiteFill : 0.f, whiteHeight = self == dbActEnt ? dbWhiteHeight : 1.f;
	float shx = self == dbActEnt ? dbShakeX : 0.f, shy = self == dbActEnt ? dbShakeY : 0.f;
	float x = floorf((float)e.x - cx), y = floorf((float)e.y - cy);
	if ((float)e.x + w < cx || (float)e.x > cx + 320.f || (float)e.y + h < cy || (float)e.y > cy + 180.f) return; // Render: camera cull
	uint32_t lineC = on ? 0xFFFFFFFFu : 0x6A8480FFu, backC = on ? 0x000000FFu : 0x1F2E2DFFu;
	rect(shx + x, shy + y, w, h, backC);
	static int psSub = -2; if (psSub == -2) psSub = findSub("objects/dreamblock/particles"); // atlas sub id: resolved once
	int ps = psSub;
	float pcx = cx + (camX - floorf(camX)), pcy = cy + (camY - floorf(camY)); // Camera.Position keeps its fraction (the matrix floors it)
	static const int qx[4] = {14, 7, 0, 7}; // particleTextures: GetSubtexture(14 / 7 / 0 / 7, 0, 7, 7)
	if (ps >= 0) for (size_t i = 0; i * 5 < a.dpart.size(); i++) {
		const uint32_t *o = &a.dpart[i * 5]; float lx, ly, to; memcpy(&lx, &o[0], 4); memcpy(&ly, &o[1], 4); memcpy(&to, &o[3], 4);
		int layer = (int)o[2]; uint32_t col = o[4];
		float f = 0.3f + 0.25f * (float)layer;
		float px = lx + pcx * f, py = ly + pcy * f; // position2 = particles[i].Position + camera * (0.3 + 0.25 * layer), then PutInside (into the WORLD rect of the block)
		float wx = (float)e.x, wy = (float)e.y;
		while (px < wx) px += w; while (px > wx + w) px -= w;
		while (py < wy) py += h; while (py > wy + h) py -= h;
		if (px >= wx + 2.f && py >= wy + 2.f && px < wx + w - 2.f && py < wy + h - 2.f) {
			int frame = layer == 0 ? 3 - (int)fmodf(to * 4.f + a.f0, 4.f) : layer == 1 ? 1 + (int)fmodf(to * 2.f + a.f0, 2.f) : 2; // only for a particle that is drawn
			float L = px + shx - cx - 3.5f, T = py + shy - cy - 3.5f; // DrawCentered(position2 + shake): the 7x7 quad lands on the pixels whose centres it covers
			spPart(ps, qx[frame], 0, 7, 7, ceilf(L - 0.5f), ceilf(T - 0.5f), col);
		}
	}
	if (whiteFill > 0.f) rect(x + shx, y + shy, w, h * whiteHeight, 0xFFFFFF00u | (uint32_t)(int)(255.f * whiteFill)); // Color.White * whiteFill
	uint32_t lc = lineC, bc = backC;
	if (whiteFill > 0.f) { lc = e4Lerp(lineC, 0xFFFFFFFFu, whiteFill); bc = e4Lerp(backC, 0xFFFFFFFFu, whiteFill); } // WobbleLine: Color.Lerp(..., Color.White, whiteFill)
	float X = x + shx, Y = y + shy;
	e4Wobble(X, Y, X + w, Y, 0.f, a.c[0], a.c[1], a.f1, lc, bc);
	e4Wobble(X + w, Y, X + w, Y + h, 0.7f, a.c[0], a.c[1], a.f1, lc, bc);
	e4Wobble(X + w, Y + h, X, Y + h, 1.5f, a.c[0], a.c[1], a.f1, lc, bc);
	e4Wobble(X, Y + h, X, Y, 2.5f, a.c[0], a.c[1], a.f1, lc, bc);
	rect(X, Y, 2, 2, lineC); rect(X + w - 2, Y, 2, 2, lineC); rect(X, Y + h - 2, 2, 2, lineC); rect(X + w - 2, Y + h - 2, 2, 2, lineC);
}

// ---- CassetteBlock.Render: per 8x8 cell a tile (autotiled against same-Index blocks, tx/ty from CassetteBlock.Added) of objects/cassetteblock/solid (collidable) or pressed<Index % n> (pressed), tinted with the block colour,
// and the BoxSide (a rect of colour * 667da5 under the block, 8 + blockHeight tall) while the block is up (blockHeight 2; collidable stands in for it; cassettePassDraw draws it).
// The images scale around groupOrigin with the group's Wiggler (BoxSide does not). Not ported: the depth swap against the player (10 / -10: an enabled block always draws in front, a pressed one behind).
unsigned clSerial = 0; // bumped by game_render_inner once per rendered frame: per-frame caches (clutter, cassette) key on it
static unsigned casSigSerial = ~0u; static uint32_t casSig = 0; // the cassette geometry signature, recomputed once per rendered frame (clSerial)
uint32_t cassetteColor(const Ent &e) { static const uint32_t cols[4] = {0x49AAF0FF, 0xF049BEFF, 0xFCDC3AFF, 0x38E04EFF}; return cols[e.d.flags & 3]; }
uint32_t cassetteDisabledColor(uint32_t col) { // colour * 667da5
	uint32_t r = (col >> 24) & 255, g = (col >> 16) & 255, b = (col >> 8) & 255;
	return ((r * 0x66 / 255) << 24) | ((g * 0x7D / 255) << 16) | ((b * 0xA5 / 255) << 8) | 0xFFu;
}
void cassetteSideDraw(const Ent &e, float cx, float cy) {
	if (e.collidable) rect(floorf((float)e.x - cx), floorf((float)e.y - cy) + (float)e.h - 8.f, (float)e.w, 10.f, cassetteDisabledColor(cassetteColor(e)));
}
void cassetteBlockDraw(const Ent &e, float cx, float cy, bool front) {
	if (e.collidable != front) return;
	uint32_t col = cassetteColor(e);
	float x = floorf((float)e.x - cx), y = floorf((float)e.y - cy);
	static int pressedN = -1; // the number of pressedNN frames in the atlas never changes while the game runs
	char nm[48];
	if (pressedN < 0) { pressedN = 0; while (true) { snprintf(nm, sizeof nm, "objects/cassetteblock/pressed%02d", pressedN); if (findSub(nm) < 0) break; pressedN++; } }
	int n = pressedN;
	int tex;
	if (e.collidable) { static int solidSub = -2; if (solidSub == -2) solidSub = findSub("objects/cassetteblock/solid"); tex = solidSub; }
	else { static std::vector<int> pressedIds; const int k = n ? e.counter % n : 0; if (k < 0) tex = -1; else { if ((size_t)k >= pressedIds.size()) pressedIds.resize((size_t)k + 1, -2); if (pressedIds[k] == -2) { snprintf(nm, sizeof nm, "objects/cassetteblock/pressed%02d", k); pressedIds[k] = findSub(nm); } tex = pressedIds[k]; } }
	if (tex < 0) { rect(x, y, (float)e.w, (float)e.h, col); return; }
	// the autotile (which of the 8 neighbour cells belong to the same block group) only depends on the cassette blocks' geometry / groups: computed once per change and kept in the entity's AdState (it ran 8 full scans of ents per cell per frame)
	if (casSigSerial != clSerial) { casSigSerial = clSerial; uint32_t sg = 2166136261u; for (const Ent &o : ents) if (o.type == E_CASSETTE && !o.removed) { sg = (sg ^ (uint32_t)o.x) * 16777619u; sg = (sg ^ (uint32_t)o.y) * 16777619u; sg = (sg ^ (uint32_t)o.w) * 16777619u; sg = (sg ^ (uint32_t)o.h) * 16777619u; sg = (sg ^ (uint32_t)o.counter) * 16777619u; } casSig = sg | 1u; }
	AdState &ad = adGet(e);
	if (ad.dpart.empty() || ad.dpart[0] != casSig) {
		ad.dpart.assign(1, casSig);
	auto same = [&](int px, int py) { for (const Ent &o : ents) if (o.type == E_CASSETTE && !o.removed && o.counter == e.counter && px + 8 > o.x && px < o.x + o.w && py + 8 > o.y && py < o.y + o.h) return true; return false; };
		for (int wx = e.x; wx < e.x + e.w; wx += 8) for (int wy = e.y; wy < e.y + e.h; wy += 8) {
bool l = same(wx - 8, wy), r2 = same(wx + 8, wy), u = same(wx, wy - 8), d = same(wx, wy + 8); int tx = -1, ty = 0;
		if (l && r2 && u && d) { if (!same(wx + 8, wy - 8)) { tx = 3; ty = 0; } else if (!same(wx - 8, wy - 8)) { tx = 3; ty = 1; } else if (!same(wx + 8, wy + 8)) { tx = 3; ty = 2; } else if (!same(wx - 8, wy + 8)) { tx = 3; ty = 3; } else { tx = 1; ty = 1; } }
		else if (l && r2 && !u && d) { tx = 1; ty = 0; } else if (l && r2 && u && !d) { tx = 1; ty = 2; } else if (l && !r2 && u && d) { tx = 2; ty = 1; } else if (!l && r2 && u && d) { tx = 0; ty = 1; }
		else if (l && !r2 && !u && d) { tx = 2; ty = 0; } else if (!l && r2 && !u && d) { tx = 0; ty = 0; } else if (l && !r2 && u && !d) { tx = 2; ty = 2; } else if (!l && r2 && u && !d) { tx = 0; ty = 2; }
			ad.dpart.push_back(tx >= 0 ? (uint32_t)(tx + 1) | ((uint32_t)ty << 8) : 0u);
		}
	}
	size_t ci = 1;
	plat_tint_mode(true); // the block colour multiplies the tile (set here: a leaked Solid mode drew flat colour tiles)
	const float wig = casWiggle(e);
	const CasBlk *cb = wig != 0.f && e.aux >= 0 ? &casBlks[(size_t)e.aux] : nullptr;
	const float sx = cb ? 1.f + wig * 0.05f * cb->wsx : 1.f, sy = cb ? 1.f + wig * 0.15f * cb->wsy : 1.f;
	for (int wx = e.x; wx < e.x + e.w; wx += 8) for (int wy = e.y; wy < e.y + e.h; wy += 8) {
		uint32_t cell = ad.dpart[ci++]; if (!cell) continue;
		const int tx = (int)(cell & 255) - 1, ty = (int)(cell >> 8);
		if (cb) spPartScaled(tex, tx * 8, ty * 8, 8, 8, x + cb->lx + ((float)(wx - e.x) - cb->lx) * sx, y + cb->ly + ((float)(wy - e.y) - cb->ly) * sy, sx, sy, col);
		else e3Tile(tex, tx, ty, x + (float)(wx - e.x), y + (float)(wy - e.y), col);
	}
	plat_tint_mode(false);
}

// ---- SeekerBarrier + SeekerBarrierRenderer (Depth 0): a white 0.15 fill per barrier and wobbling white 0.15 edge lines on every side tile whose outside neighbour is not another barrier tile
// (Edge.GetWaveAt: (1 + (sin(t) * 2 + sin(t * 0.25)) * SineInOut(YoYo(along / length))) with t = time * 3 + along * 0.25; the line runs from the boundary outward by the wave height).
// OnRenderBloom (and BloomRenderer's own barrier rects): the same rects and wave lines, white, into the bloom mask. Not ported: the per-edge view culling, Solidify / Flash (unused by Render).
void seekerBarrierDraw(const Ent &e, float cx, float cy, bool front) {
	if (front) return;
	float x = floorf((float)e.x - cx), y = floorf((float)e.y - cy);
	rect(x, y, (float)e.w, (float)e.h, 0xFFFFFF26u);
	bloomAddWhite((float)e.x, (float)e.y, (float)e.w, (float)e.h);
	auto inside = [&](int px, int py) { for (const Ent &o : ents) if (o.type == E_SEEKERBARRIER && !o.removed && px >= o.x && px < o.x + o.w && py >= o.y && py < o.y + o.h) return true; return false; };
	float time = (float)frameCounter / 60.f * 3.f;
	auto wave = [&](float along, float length) {
		if (along <= 1.f || along >= length - 1.f) return 0.f;
		float t = time + along * 0.25f, n = sinf(t) * 2.f + sinf(t * 0.25f), p = along / length, yy = p < 0.5f ? p * 2.f : 2.f - p * 2.f; // Calc.YoYo
		float se = -(cosf((float)M_PI * yy) - 1.f) / 2.f; // Ease.SineInOut
		return 1.f + n * se;
	};
	static const int dirs[4][2] = {{0, -1}, {0, 1}, {-1, 0}, {1, 0}};
	for (int d = 0; d < 4; d++) {
		int vx = dirs[d][0], vy = dirs[d][1], ax = -vy, ay = vx; // outward normal, direction along the edge
		float length = (float)(vx ? e.h : e.w);
		for (int tx = e.x; tx < e.x + e.w; tx += 8) for (int ty = e.y; ty < e.y + e.h; ty += 8) {
			bool edgeTile = vx < 0 ? tx == e.x : vx > 0 ? tx + 8 >= e.x + e.w : vy < 0 ? ty == e.y : ty + 8 >= e.y + e.h;
			if (!edgeTile || inside(tx + 4 + vx * 8, ty + 4 + vy * 8)) continue;
			float sx = (float)tx + 4.f + (float)(vx - ax) * 4.f - (float)e.x, sy = (float)ty + 4.f + (float)(vy - ay) * 4.f - (float)e.y; // edge start relative to the barrier
			for (int i = 0; i < 8; i++) {
				float px = x + sx + (float)ax * (float)i, py = y + sy + (float)ay * (float)i;
				float along = (ax + ay > 0) ? ((ax ? sx : sy) + (float)i) : (length - ((ax ? sx : sy)) - (float)i);
				float w = wave(along, length);
				e4Line(px, py, px + (float)vx * w, py + (float)vy * w, 0xFFFFFF26u);
				if (w != 0.f) { // the same 1 px quad in world space (e4Line: thickness along (-uy, ux) of the line's direction u)
					const float ux = (float)vx * (w < 0.f ? -1.f : 1.f), uy = (float)vy * (w < 0.f ? -1.f : 1.f);
					const float x0 = (float)e.x + sx + (float)ax * (float)i, y0 = (float)e.y + sy + (float)ay * (float)i, x1 = x0 + (float)vx * w - uy, y1 = y0 + (float)vy * w + ux;
					bloomAddWhite(fminf(x0, x1), fminf(y0, y1), fabsf(x1 - x0), fabsf(y1 - y0));
				}
			}
		}
	}
}

// ClutterBlockGenerator / ClutterBlock: entities/clutter.cpp.

// ---- JumpthruPlatform.Awake (Depth -60): texture objects/jumpthru/<name> where name = the placement's "texture" (d.flags: 0 default, 1 wood, 2 dream, 3 temple, 4 templeB, 5 cliffside, 6 reflection, 7 core, 8 moonD)
// or AreaData.Jumpthru for the chapter (4 cliffside, 5/7 temple, 6 reflection, 9 core, otherwise wood). Column 0 / last column are the end tiles (row 1 when no solid touches that side), inner columns random.
void jumpThruDraw(const Ent &e, float cx, float cy) {
	static const char *names[9] = {"", "wood", "dream", "temple", "templeB", "cliffside", "reflection", "core", "moonD"};
	int k = e.d.flags; if (k < 0 || k > 8) k = 0;
	const char *nm = names[k];
	if (!k) { int a = spArea(); nm = a == 4 ? "cliffside" : (a == 5 || a == 7) ? "temple" : a == 6 ? "reflection" : a == 9 ? "core" : "wood"; }
	static const char *jtName[12]; static int jtSub[12]; static int jtN = 0; // nm is one of a few string literals: its sub id is resolved once per name
	int tex = -2; for (int q = 0; q < jtN; q++) if (jtName[q] == nm) { tex = jtSub[q]; break; }
	if (tex == -2) { char full[64]; snprintf(full, sizeof full, "objects/jumpthru/%s", nm); tex = findSub(full); if (jtN < 12) { jtName[jtN] = nm; jtSub[jtN] = tex; jtN++; } }
	if (tex < 0) tex = texSub[T_JUMPTHRU];
	if (tex < 0) return;
	int cols = e.w / 8, num = subs[(size_t)tex].w / 8;
	auto solidAt = [&](int px, int py) { if (solidPoint(px, py)) return true; for (const Ent &o : ents) if (&o != &e && !o.removed && o.collidable && o.isSolid() && px >= o.x && px < o.x + o.w && py >= o.y && py < o.y + o.h) return true; return false; };
	float x = floorf((float)e.x - cx), y = floorf((float)e.y - cy);
	for (int i = 0; i < cols; i++) {
		int tx, ty;
		if (i == 0) { tx = 0; ty = solidAt(e.x - 1, e.y + 2) ? 0 : 1; }
		else if (i == cols - 1) { tx = num - 1; ty = solidAt(e.x + e.w, e.y + 2) ? 0 : 1; }
		else { tx = 1 + e3Hash(i, e.x, e.y) % (num > 2 ? num - 2 : 1); ty = e3Hash(e.y, i, e.x) & 1; }
		e3Tile(tex, tx, ty, x + (float)(i * 8), y);
	}
}

// ---- BladeRotateSpinner / BladeTrackSpinner (Depth -50): sprite "templeBlade" ("idle", "spin" = frames 1-5 then idle) at Position, with the P_Trail particles.
// Rotate: "spin" every 1 s (OnInterval(1)), trail 2 particles every 0.04 s. Track: "spin" + (after the first) the bladespinner_spin sfx at every OnTrackStart (end of a pause), trail only between OnTrackStart and OnTrackEnd.
// MirrorReflection: mirror.cpp draws it into the sources target (no particles then). The trail is emitted from this draw (once per unfrozen frame), so it only runs while the blade is on screen.
void bladeDraw(const Ent &e, float cx, float cy) {
	if (!e.visible || e.removed) return;
	bool fresh; AdState &a = adGet(e, &fresh);
	const bool star = spArea() == 10; // Level.cs: Area 10 builds StarRotateSpinner / StarTrackSpinner (sprite "moonBlade": idle0-2 / spin0-2, colorID 0-2, P_Trail[colorID])
	if (fresh) { int cid = star ? (int)((unsigned)e3Hash(e.x, e.y, 7) % 3u) : 0; a.spr.push_back(adMake(star ? "moonBlade" : "templeBlade", star ? (cid == 0 ? "idle0" : cid == 1 ? "idle1" : "idle2") : "idle")); a.mark = 1; a.mark2 = cid; } // mark: the track blade was moving last frame; mark2: colorID
	Sprite &s = a.spr[0];
	if (star) {
		auto spin = [&]() { a.mark2 = (a.mark2 + 1) % 3; s.play(a.mark2 == 0 ? "spin0" : a.mark2 == 1 ? "spin1" : "spin2", true); };
		if (adTick(a)) {
			if (e.type == E_ROTSPIN) {
				if (sceneOnInterval(0.03f)) if (!mrSuppress) pEmitN(PS_BG, PT_StarTrackSpinner_P_Trail[a.mark2], 1, e.fx, e.fy, 3.f, 3.f); // Moving && OnInterval(0.03)
				if (sceneOnInterval(0.8f)) spin();                                                                                          // OnInterval(0.8): colorID++, Play("spin" + colorID)
			} else {
				bool moving = e.pause <= 0.f;
				if (fresh) spin(); // Awake: OnTrackStart (hasStarted false -> no sfx)
				if (moving && a.mark == 0) { spin(); Audio::Play("event:/game/05_mirror_temple/bladespinner_spin", e.fx, e.fy); }
				a.mark = moving ? 1 : 0;
				if (moving && e.active && sceneOnInterval(0.03f)) if (!mrSuppress) pEmitN(PS_BG, PT_StarTrackSpinner_P_Trail[a.mark2], 1, e.fx, e.fy, 3.f, 3.f);
			}
			s.update();
		}
		s.render(e.fx, e.fy, cx, cy);
		return;
	}
	if (adTick(a)) {
		if (e.type == E_ROTSPIN) {
			if (sceneOnInterval(1.f)) s.play("spin", true);
			if (sceneOnInterval(0.04f)) if (!mrSuppress) pEmitN(PS_BG, PT_BladeTrackSpinner_P_Trail, 2, e.fx, e.fy, 3.f, 3.f);
		} else {
			bool moving = e.pause <= 0.f;
			if (fresh) s.play("spin", true); // Awake: OnTrackStart (hasStarted false -> no sfx)
			if (moving && a.mark == 0) { s.play("spin", true); Audio::Play("event:/game/05_mirror_temple/bladespinner_spin", e.fx, e.fy); } // OnTrackStart after a pause
			a.mark = moving ? 1 : 0;
			if (moving && e.active && sceneOnInterval(0.04f)) if (!mrSuppress) pEmitN(PS_BG, PT_BladeTrackSpinner_P_Trail, 2, e.fx, e.fy, 3.f, 3.f);
		}
		s.update();
	}
	s.render(e.fx, e.fy, cx, cy);
}

// ---- Spikes of type "tentacles" (Spikes.AddTentacle): one "tentacles" sprite (anim "0".."2", random start frame, random mirror) per 16 px (+ a half-step one for an odd 8 px count), rotated by direction.
void tentacleSpikeDraw(const Ent &e, float cx, float cy) {
	int dir = e.type - E_SPIKEU, size = dir < 2 ? e.w : e.h, whole = size / 16, n = whole + ((size / 8) % 2 == 1 ? 1 : 0);
	bool fresh; AdState &a = adGet(e, &fresh);
	if (fresh) for (int i = 0; i < n; i++) {
		int h = e3Hash(e.x, e.y, i);
		char an[2] = {(char)('0' + h % 3), 0};
		Sprite s = adMake("tentacles", an);
		if (s.cur && !s.cur->frames.empty()) { s.frame = (h >> 4) % (int)s.cur->frames.size(); s.shown = s.cur->frames[(size_t)s.frame]; }
		s.scx = (h >> 9) & 1 ? 1.f : -1.f; // Random.Choose(-1, 1)
		float along = ((i < whole ? (float)i : (float)whole - 0.5f) + 0.5f) * 16.f;
		s.px = dir < 2 ? along : 0.f; s.py = dir < 2 ? 0.f : along;
		if (dir == 0) { s.rot = 0.f; s.py += 1.f; } // Up: -90 deg, +Y; every direction adds another +90 deg
		else if (dir == 3) { s.rot = (float)M_PI / 2.f; s.px -= 1.f; }
		else if (dir == 2) { s.rot = (float)M_PI * 1.5f; s.px += 1.f; }
		else { s.rot = (float)M_PI; s.py -= 1.f; }
		a.spr.push_back(s);
	}
	bool tick = adTick(a);
	for (Sprite &s : a.spr) { if (tick) s.update(); s.render((float)e.x, (float)e.y, cx, cy); }
}

// ---- MoveBlock.Debris (Actor, hitbox 4x4): one per 8x8 cell when a MoveBlock breaks. Blast away from the block centre (60 + rand 60 px/s), fall with gravity 400 and bounce (x -0.5, y -0.25, sfx debris_stone),
// stop (Collidable = false) 2.2 s later, shake while the block waits to re-form, then fly home along a SimpleCurve (0.65 s CubeOut, scale 1 -> 1.5). Random values come from a position hash.
// Not ported: the fade while Level.Transitioning, the SoundFollowsDebrisCenter 3D position, Actor squish.
std::vector<MbDebris> mbDebrisV;
static uint32_t mbOwner(const Ent &e) { return (uint32_t)(e.roomIdx << 16 | e.entIdx); }
static bool mbdSolid(float x, float y) { return solidAny((int)floorf(x) - 2, (int)floorf(y) - 2, (int)floorf(x) + 2, (int)floorf(y) + 2); }
void mbDebrisSpawn(int i) {
	const Ent &b = ents[(size_t)i]; float ccx = (float)b.x + (float)b.w / 2.f, ccy = (float)b.y + (float)b.h / 2.f;
	for (int ix = 0; ix < b.w; ix += 8) for (int iy = 0; iy < b.h; iy += 8) {
		MbDebris d; d.owner = mbOwner(b); d.x = (float)b.x + (float)ix + 4.f; d.y = (float)b.y + (float)iy + 4.f;
		int h = e3Hash(b.x + ix, b.y + iy, 11);
		float dx = d.x - ccx, dy = d.y - ccy, l = sqrtf(dx * dx + dy * dy), len = 60.f + (float)(h % 1000) / 1000.f * 60.f;
		if (l > 0.f) { d.sx = dx / l * len; d.sy = dy / l * len; }
		d.hx = b.startX + (float)ix + 4.f; d.hy = b.startY + (float)iy + 4.f; d.tex = (h >> 10) % 3; d.flip = (h >> 12) & 1; d.rot = (float)((h >> 13) % 6283) / 1000.f;
		d.spin = (3.4906585f + (float)((h >> 8) % 1000) / 1000.f * (10.471975f - 3.4906585f)) * ((h >> 20) & 1 ? 1.f : -1.f);
		mbDebrisV.push_back(d);
	}
}
void mbDebrisStop(int i) { uint32_t o = mbOwner(ents[(size_t)i]); for (MbDebris &d : mbDebrisV) if (d.owner == o) d.col = false; }
void mbDebrisShake(int i) { uint32_t o = mbOwner(ents[(size_t)i]); for (MbDebris &d : mbDebrisV) if (d.owner == o) d.shaking = true; }
void mbDebrisReturn(int i, float dur) {
	uint32_t o = mbOwner(ents[(size_t)i]);
	for (MbDebris &d : mbDebrisV) if (d.owner == o) {
		if (d.x < camX) d.x = camX - 8.f; if (d.y < camY) d.y = camY - 8.f; if (d.x > camX + 320.f) d.x = camX + 328.f; if (d.y > camY + 180.f) d.y = camY + 188.f;
		d.returning = true; d.ease = 0.f; d.dur = dur;
		float vx = d.hx - d.x, vy = d.hy - d.y, l = sqrtf(vx * vx + vy * vy); if (l > 0.f) { vx /= l; vy /= l; }
		float m = (16.f * (float)(rand() % 1000) / 1000.f + 16.f) * (rand() & 1 ? 1.f : -1.f);
		d.cx = (d.x + d.hx) / 2.f + vy * m; d.cy = (d.y + d.hy) / 2.f - vx * m; // SimpleCurve(Position, home, control)
		d.stx = d.x; d.sty = d.y; // start point
	}
}
void mbDebrisRemove(int i) { uint32_t o = mbOwner(ents[(size_t)i]); for (size_t k = 0; k < mbDebrisV.size(); k++) if (mbDebrisV[k].owner == o) { mbDebrisV.erase(mbDebrisV.begin() + (long)k); k--; } }
void mbDebrisClear() { mbDebrisV.clear(); }
static bool mbdMoveH(MbDebris &d, float amt) { d.remX += amt; int n = roundEven(d.remX); if (!n) return false; d.remX -= (float)n; int s = n > 0 ? 1 : -1; for (; n != 0; n -= s) { if (!mbdSolid(d.x + (float)s, d.y)) d.x += (float)s; else { d.remX = 0.f; d.sx = -d.sx * 0.5f; return true; } } return false; }
static bool mbdMoveV(MbDebris &d, float amt) {
	d.remY += amt; int n = roundEven(d.remY); if (!n) return false; d.remY -= (float)n; int s = n > 0 ? 1 : -1;
	for (; n != 0; n -= s) {
		if (!mbdSolid(d.x, d.y + (float)s)) d.y += (float)s;
		else {
			d.remY = 0.f;
			if (d.first || d.sy > 50.f) Audio::Play("event:/game/general/debris_stone", d.x, d.y, "debris_velocity", styClampedMap(d.sy, 0.f, 600.f));
			if (d.sy > 0.f && d.sy < 40.f) d.sy = 0.f; else d.sy = -d.sy * 0.25f;
			d.first = false; return true;
		}
	}
	return false;
}
void mbDebrisUpdate() {
	for (MbDebris &d : mbDebrisV) {
		if (!d.returning) {
			if (d.col) {
				d.sx = approach(d.sx, 0.f, DT * 100.f);
				if (!mbdSolid(d.x, d.y + 1.f)) d.sy += 400.f * DT;
				mbdMoveH(d, d.sx * DT); mbdMoveV(d, d.sy * DT);
			}
			if (d.shaking && sceneOnInterval(0.05f)) { d.shakeX = (float)(rand() % 3 - 1); d.shakeY = (float)(rand() % 3 - 1); }
		} else {
			float t = easeCubeOut(d.ease), u = 1.f - t; // returnCurve (start in remembered point)
			d.x = u * u * d.stx + 2.f * u * t * d.cx + t * t * d.hx; d.y = u * u * d.sty + 2.f * u * t * d.cy + t * t * d.hy;
			d.ease = approach(d.ease, 1.f, DT / d.dur); d.scale = 1.f + d.ease * 0.5f;
		}
		d.rot += d.spin * fminf(fmaxf((fabsf(d.sy) - 50.f) / 100.f, 0.f), 1.f) * DT;
	}
}
void mbDebrisRender(float cx, float cy) {
	for (const MbDebris &d : mbDebrisV) {
		static std::vector<int> debrisIds; if (d.tex < 0) continue; if ((size_t)d.tex >= debrisIds.size()) debrisIds.resize((size_t)d.tex + 1, -2);
		if (debrisIds[d.tex] == -2) { char nm[48]; snprintf(nm, sizeof nm, "objects/moveBlock/debris%02d", d.tex); debrisIds[d.tex] = findSub(nm); }
		const int s = debrisIds[d.tex]; if (s < 0) continue;
		const Sub &u = subs[(size_t)s];
		drawSubRot(s, floorf(d.x + d.shakeX - cx), floorf(d.y + d.shakeY - cy), u.w * 0.5f, u.h * 0.5f, d.flip ? -d.scale : d.scale, d.scale, d.rot, 0);
	}
}

// ---- TempleMirrorPortal.ActivateRoutine / BeforeRender / Render: bufferAlpha (+1 / s), bufferTimer (+4 / s), 50 debris blobs flying into the portal.
// The original draws 10 purple-lerped rotating copies of objects/temple/portal/portal into a 120x64 render target (cleared Black) and blits it at bufferAlpha; the port draws the same layers
// straight onto the screen over a black 120x64 rect (rotated draws are not clipped, so a copy larger than the window overlaps the frame). Not ported: RenderDisplacement (the shimmer around it).
struct MpDebris { float dx = 0, dy = 0, dur = 1, pct = 0; bool on = false; };
float mpBufAlpha = 0.f, mpBufTimer = 0.f, mpDebrisStart = 0.f; static MpDebris mpDeb[50]; bool mpSwirlOn = false;
void mpSwirlReset() { mpBufAlpha = mpBufTimer = mpDebrisStart = 0.f; mpSwirlOn = false; for (MpDebris &d : mpDeb) d = MpDebris(); }
void mpSwirlStep() { // one ActivateRoutine iteration (the lighting fall stays in cutscenes/ch5.cpp)
	mpSwirlOn = true;
	mpBufAlpha = approach(mpBufAlpha, 1.f, DT); mpBufTimer += 4.f * DT;
	if (mpDebrisStart < 50.f) { MpDebris &d = mpDeb[(int)mpDebrisStart]; float a = prFloat() * 6.2831855f; d.dx = cosf(a); d.dy = sinf(a); d.on = true; d.dur = 0.5f + prFloat() * 0.7f; }
	mpDebrisStart += DT * 10.f;
	for (MpDebris &d : mpDeb) if (d.on) { d.pct = fmodf(d.pct, 1.f); d.pct += DT / d.dur; }
}
void mpSwirlDraw(float px, float py) { // Bg is already drawn; px, py = the portal's screen position
	if (!mpSwirlOn || mpBufAlpha <= 0.f) return;
	uint32_t a = (uint32_t)(fminf(mpBufAlpha, 1.f) * 255.f);
	rect(floorf(px - 60.f), floorf(py - 32.f), 120.f, 64.f, 0x00000000u | a);
	int s = findSub("objects/temple/portal/portal"); if (s < 0) return;
	const Sub &u = subs[(size_t)s];
	plat_tint_mode(true);
	for (int i = 0; i < 10; i++) {
		float num = fmodf(mpBufTimer, 1.f) * 0.1f + (float)i / 10.f;
		uint32_t c = ((uint32_t)(128.f * num) << 24) | ((uint32_t)(128.f * num) << 8) | a; // Color.Lerp(Black, Purple, num) * bufferAlpha
		drawSubRot(s, floorf(px), floorf(py), u.w * 0.5f, u.h * 0.5f, num, num, 6.2831855f * num, c);
	}
	plat_tint_mode(false);
}
void mpDebrisDraw(float px, float py) {
	if (!mpSwirlOn) return;
	int s = findSub("particles/blob"); if (s < 0) return;
	const Sub &u = subs[(size_t)s];
	plat_tint_mode(true);
	for (int i = 0; i < 50; i++) {
		const MpDebris &d = mpDeb[i]; if (!d.on) continue;
		float num = easeSineOut(fminf(d.pct, 1.f)), dist = (1.f - num) * (190.f - lvZoom * 30.f);
		uint32_t r = (uint32_t)(244.f * (1.f - num)), g = (uint32_t)(66.f * (1.f - num)), b = (uint32_t)(212.f * (1.f - num)); // Lerp(f442d4, 000000, num)
		float sc = 1.f + (0.2f - 1.f) * fminf(fmaxf(num, 0.f), 1.f);
		drawSubRot(s, floorf(px + d.dx * dist), floorf(py + d.dy * dist), u.w * 0.5f, u.h * 0.5f, sc, sc, (float)i * 0.05f, (r << 24) | (g << 16) | (b << 8) | 0xFFu);
	}
	plat_tint_mode(false);
}

// DreamBlock.FootstepRipple(position): if (playerHasDreamDash) Displacement.AddBurst(position, 0.5, 0, 40) clipped to the block's collider (WorldClipPadding 1).
// The callers (Player.Jump wall jump, Player.OnCollideV landing, Player.ClimbBegin) test `SurfaceIndex.GetPlatformByPriority(CollideAll<Platform>(probe)) is DreamBlock`: CollideAll<Platform> lists every collidable
// Platform (Solid AND JumpThru) overlapping the player's collider at the probe in Tracker order (SolidTiles were added first, then the room's entities in order), and the winner is the first one with the highest
// SurfaceSoundPriority (strictly greater replaces: all 0 except IntroPavement = 10).
void dreamFootstepRipple(int pl, int pt, int pr, int pb, float rx, float ry) {
	int best = -1, bestPrio = 0; bool tiles = tilesRect(pl, pt, pr, pb);
	if (tiles) { best = -2; bestPrio = 0; }
	for (size_t i = 0; i < ents.size(); i++) {
		const Ent &e = ents[i];
		if (e.removed || !e.collidable || !(e.isSolid() || e.isJumpThru())) continue;
		if (!overlap(pl, pt, pr, pb, e.l(), e.t(), e.r(), e.b())) continue;
		int prio = e.type == E_PAVEMENT ? 10 : 0;
		if (best == -1 || prio > bestPrio) { best = (int)i; bestPrio = prio; }
	}
	if (best < 0 || ents[(size_t)best].type != E_DREAMBLOCK) return;
	if (!(invDreamDash || (best == dbActEnt && dbActOn))) return; // playerHasDreamDash
	DisplacementBurst &bu = displacementAddBurst(rx, ry, 0.5f, 0.f, 40.f); bu.clipEnt = best; bu.clipPad = 1;
}
