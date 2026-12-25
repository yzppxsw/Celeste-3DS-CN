// spinners.cpp - the drawing half of CrystalStaticSpinner.cs and DustGraphic.cs / DustStaticSpinner.cs / DustStyles.cs (ported from the decompile).
//
// CrystalStaticSpinner: colour from Level.cs ("spinner": Area 5 Red, Area 6 Purple, else Blue; the Core (Area 9) follows Level.CoreMode), CreateSprites (one random fg frame per
// spinner, up to four 14x14 quarter images, left out where SolidTiles touch unless attachToSolid), AddSprite (a rotated bg filler between every pair of spinners closer than 24 px)
// and the Border entity (every image again, black, one pixel up / down / left / right, behind the filler and the spinner). Passes keep the original depths:
// Border -8498, filler -8499, spinner -8500. Rainbow (Area 10, Farewell): the white textures tinted by GetHue (spRainbow).
// Deviation: Calc.Random is time-seeded in the game; the port seeds a DotNetRandom from the spinner position (like the other entity sweeps).
//
// DustGraphic: the component's Render (the rotating Base / Overlay nodes and the centre), Update (timer, eye approach / follow, blink coroutine, shake), OnHitPlayer (deadEyes),
// AddDustNodesIfInCamera (nodes enabled by the 8x8 solid checks, autoExpandDust spacing, the 25 per frame limit) and Eyeballs (depth - 1).
// DustEdges (Depth -48, behind the bunnies): every DustEdge (the bunny bodies, the triggered TriggerSpikes dust) is drawn white into a 320 x 180 target, then Dust.fx
// (decoded from Effects/Dust.xnb, ps_2_0) runs over it on the CPU (a read-back like mirror.cpp / distort.cpp):
//   a = max(alpha of the 4 neighbours, the pixel itself excluded); n = lerp(noiseFrom(frac(uv + 1 + noiseFromPos)), noiseTo(frac(uv + 1 + noiseToPos)), noiseEase).r;
//   i = floor(n * 3): colour = DustStyles.EdgeColors[i]; out = (colour, 1) * a
// so the silhouette, grown by one pixel, is filled with the slowly changing noise colours. The noise textures are 128 x 72 random reds (linear, wrapped).
// Option FXP_DUSTEDGES ("Dust outlines", on by default).
#include "game_internal.h"

std::map<std::string, int> spSubCache;
static int spSub(const char *name) { auto it = spSubCache.find(name); if (it != spSubCache.end()) return it->second; int s = findSub(name); spSubCache[name] = s; return s; }
static int spSubF(const char *fmt, const char *a, int i) { char b[96]; snprintf(b, sizeof b, fmt, a, i); return spSub(b); }

// draws the region (qx,qy,qw,qh) of the sub's virtual frame so that its top-left lands on (dx,dy) (MTexture.GetSubtexture keeps the DrawOffset)
void spPart(int s, int qx, int qy, int qw, int qh, float dx, float dy, uint32_t tint) {
	if (s < 0) return;
	const Sub &u = subs[(size_t)s];
	int l = std::max(qx, u.tx), t = std::max(qy, u.ty), r = std::min(qx + qw, u.tx + u.tw), b = std::min(qy + qh, u.ty + u.th);
	if (r <= l || b <= t) return;
	drawCalls++;
	plat_draw(u.page, u.x + l - u.tx, u.y + t - u.ty, r - l, b - t, dx + (float)(l - qx), dy + (float)(t - qy), 0.f, 0.f, 1.f, 1.f, tint);
}
void spPartScaled(int s, int qx, int qy, int qw, int qh, float dx, float dy, float sx, float sy, uint32_t tint) { // spPart with the part scaled from its top-left (dx, dy)
	if (s < 0) return;
	const Sub &u = subs[(size_t)s];
	int l = std::max(qx, u.tx), t = std::max(qy, u.ty), r = std::min(qx + qw, u.tx + u.tw), b = std::min(qy + qh, u.ty + u.th);
	if (r <= l || b <= t) return;
	drawCalls++;
	plat_draw(u.page, u.x + l - u.tx, u.y + t - u.ty, r - l, b - t, dx + (float)(l - qx) * sx, dy + (float)(t - qy) * sy, 0.f, 0.f, sx, sy, tint);
}

int spArea() { return mapNames[mapIndex][0] - '0'; }
bool spinnerIsDust(const Ent &e) { // Level.cs "spinner": Area 3, or Area 7 in a "d-" room
	int a = spArea();
	if (a == 3) return true;
	return a == 7 && e.roomIdx >= 0 && e.roomIdx < (int)map.rooms.size() && map.rooms[(size_t)e.roomIdx].name.compare(0, 2, "d-") == 0;
}
static bool spInView(float x, float y, float cx, float cy) { return x > cx - 16.f && y > cy - 16.f && x < cx + 320.f + 16.f && y < cy + 180.f + 16.f; } // CrystalStaticSpinner.InView

// ------------------------------------------------------------------ CrystalStaticSpinner
std::vector<CrystalGfx> crysG;

static uint32_t spHsv(float h, float sat, float v) { // Calc.HsvToColor -> 0xRRGGBBAA
	float r = v, g = v, b = v; if (sat > 0.f) { h = (h - floorf(h)) * 6.f; int i = (int)h; float f = h - (float)i, p = v * (1.f - sat), q = v * (1.f - sat * f), t = v * (1.f - sat * (1.f - f));
		switch (i % 6) { case 0: r = v; g = t; b = p; break; case 1: r = q; g = v; b = p; break; case 2: r = p; g = v; b = t; break; case 3: r = p; g = q; b = v; break; case 4: r = t; g = p; b = v; break; default: r = v; g = p; b = q; break; } }
	return ((uint32_t)(r * 255.f + 0.5f) << 24) | ((uint32_t)(g * 255.f + 0.5f) << 16) | ((uint32_t)(b * 255.f + 0.5f) << 8) | 0xFFu;
}
// CrystalStaticSpinner.GetHue (CrystalColor.Rainbow, Area 10): ((|position| + TimeActive * 50) % 280) / 280 -> YoYo -> hue 0.4 + yoyo * 0.4, s 0.4, v 0.9. The colours are refreshed every 0.08 s (UpdateHue on OnInterval(0.08, offset)),
// so the time is quantised to that step; offset = the spinner's own Calc.Random.NextFloat() (derived from its position).
static uint32_t spRainbow(float wx, float wy, float off) {
	float t = floorf((sceneTime - off * 0.08f) / 0.08f) * 0.08f + off * 0.08f; if (t < 0.f) t = 0.f;
	float v = fmodf(sqrtf(wx * wx + wy * wy) + t * 50.f, 280.f) / 280.f, yy = v <= 0.5f ? v * 2.f : 1.f - (v - 0.5f) * 2.f;
	return spHsv(0.4f + yy * 0.4f, 0.4f, 0.9f);
}
static const char *spColorName() { // fgTextureLookup / bgTextureLookup (Blue / Red / Purple)
	int a = spArea();
	if (a == 9) return coreMode == 2 ? "blue" : "red"; // CoreModeListener: Cold -> Blue, Hot -> Red
	if (a == 10) return "white"; // CrystalColor.Rainbow (Level.cs: Area 10): the white textures tinted by GetHue
	return a == 5 ? "red" : a == 6 ? "purple" : "blue";
}
static void crystalCreateSprites(Ent &e) { // CreateSprites + AddSprite for every other spinner of the same attach mode within 24 px (entity.X >= X)
	e.sg = (int)crysG.size(); crysG.emplace_back(); CrystalGfx &g = crysG.back();
	DotNetRandom rnd; rnd.init(e.x * 7919 + e.y * 104729 + e.roomIdx);
	g.frame = rnd.next(4); // Calc.Random.Choose(fg subtextures)
	bool attach = e.d.flags & 1;
	auto solidCheck = [&](float px, float py) { return !attach && tilesRect((int)floorf(px), (int)floorf(py), (int)floorf(px) + 1, (int)floorf(py) + 1); }; // SolidCheck: SolidTiles only
	g.q[0] = !solidCheck(e.fx - 4.f, e.fy - 4.f); g.q[1] = !solidCheck(e.fx + 4.f, e.fy - 4.f); g.q[2] = !solidCheck(e.fx + 4.f, e.fy + 4.f); g.q[3] = !solidCheck(e.fx - 4.f, e.fy + 4.f);
	for (const Ent &o : ents) {
		if (&o == &e || o.type != E_SPINNER || o.removed || spinnerIsDust(o) || (bool)(o.d.flags & 1) != attach || o.fx < e.fx) continue;
		float dx = o.fx - e.fx, dy = o.fy - e.fy;
		if (sqrtf(dx * dx + dy * dy) >= 24.f) continue;
		rnd.next(1); // Choose(bg subtextures) (one frame)
		g.fill.push_back({dx * 0.5f, dy * 0.5f, rnd.next(4)});
	}
}
// ---- The same quads from static vertex buffers (plat_squads_*): a spinner's quads are made once, in the order of the loops below, one stream per pass (0 the pre-merged borders, 1 the black copies,
// 2 the fillers, 3 the quarters). A pass then draws the runs of neighbouring spinners with one call each. All or nothing per frame: false = draw directly.
static const int SP_MAXQ = 64; // quads of one spinner in one pass
struct SpBuild { PSQuad q[SP_MAXQ]; int n = 0, page = -1; bool ok = true;
	void add(int page_, int sx, int sy, int sw, int sh, float x, float y, int ox, int oy, int rot, bool black) {
		const float x2 = x * 2.f, y2 = y * 2.f;
		if (n >= SP_MAXQ || (page >= 0 && page != page_) || x2 != floorf(x2) || y2 != floorf(y2) || fabsf(x2) > 8000.f || fabsf(y2) > 8000.f || ox < -128 || ox > 127 || oy < -128 || oy > 127) { ok = false; return; }
		page = page_; q[n++] = {(uint16_t)page_, (uint16_t)sx, (uint16_t)sy, (uint16_t)sw, (uint16_t)sh, (int16_t)x2, (int16_t)y2, (int8_t)ox, (int8_t)oy, (uint8_t)rot, (uint8_t)black};
	}
	void part(int s, int qx_, int qy_, int qw, int qh, float dx, float dy, bool black) { // spPart
		if (s < 0) return;
		const Sub &u = subs[(size_t)s];
		int l = std::max(qx_, u.tx), t = std::max(qy_, u.ty), r = std::min(qx_ + qw, u.tx + u.tw), b = std::min(qy_ + qh, u.ty + u.th);
		if (r <= l || b <= t) return;
		add(u.page, u.x + l - u.tx, u.y + t - u.ty, r - l, b - t, dx + (float)(l - qx_), dy + (float)(t - qy_), 0, 0, 0, black);
	}
	void filler(int s, float x, float y, int rotq, bool black) { // drawSubRot(s, x, y, 12, 12, 1, 1, rotq * PI / 2)
		if (s < 0) return;
		const Sub &u = subs[(size_t)s];
		add(u.page, u.x, u.y, u.tw, u.th, x, y, 12 - u.tx, 12 - u.ty, rotq & 3, black);
	}
};
[[maybe_unused]] static bool crystalSpinnersBuffered(const std::vector<Ent *> &vis, const char *col, int bg, float cx, float cy) {
	static int baseGen = 0; static float x0 = 0.f, y0 = 0.f;
	static const int qx[4] = {0, 10, 10, 0}, qy[4] = {0, 0, 10, 10};
	if (clipOn) return false;
	const int gen = plat_squads_generation();
	if (gen != baseGen) { baseGen = gen; x0 = floorf(vis[0]->fx); y0 = floorf(vis[0]->fy); }
	const float ox = floorf(vis[0]->fx - cx) - (vis[0]->fx - x0), oy = floorf(vis[0]->fy - cy) - (vis[0]->fy - y0); // the buffer origin in the view
	for (Ent *p : vis) {
		if (p->fx != floorf(p->fx) || p->fy != floorf(p->fy) || floorf(p->fx - cx) != p->fx - x0 + ox || floorf(p->fy - cy) != p->fy - y0 + oy) return false;
		CrystalGfx &g = crysG[(size_t)p->sg]; CrystalSeg &v = g.vb;
		if (v.gen != gen || v.col != col || v.fx != p->fx || v.fy != p->fy) {
			const float px = p->fx - x0, py = p->fy - y0;
			const bool pre = g.olSub[0] >= 0 && g.olSub[1] >= 0 && g.olSub[2] >= 0 && g.olSub[3] >= 0;
			static SpBuild b[4]; for (SpBuild &s : b) { s.n = 0; s.page = -1; s.ok = true; }
			if (pre) for (int k = 0; k < 4; k++) if (g.q[k]) b[0].part(g.olSub[k], 0, 0, 16, 16, px - 12.f + (float)qx[k] - 1.f, py - 12.f + (float)qy[k] - 1.f, false);
			static const float dx4[4] = {0.f, 0.f, -1.f, 1.f}, dy4[4] = {-1.f, 1.f, 0.f, 0.f};
			for (int o = 0; o < 4; o++) {
				if (!pre) for (int k = 0; k < 4; k++) if (g.q[k]) b[1].part(g.fgSub, qx[k], qy[k], 14, 14, px - 12.f + (float)qx[k] + dx4[o], py - 12.f + (float)qy[k] + dy4[o], true);
				for (const SpFiller &f : g.fill) if (bg >= 0) b[1].filler(bg, px + f.ox + dx4[o], py + f.oy + dy4[o], f.rotq, true);
			}
			for (const SpFiller &f : g.fill) if (bg >= 0) b[2].filler(bg, px + f.ox, py + f.oy, f.rotq, false);
			for (int k = 0; k < 4; k++) if (g.q[k]) b[3].part(g.fgSub, qx[k], qy[k], 14, 14, px - 12.f + (float)qx[k], py - 12.f + (float)qy[k], false);
			v.gen = 0;
			for (int s = 0; s < 4; s++) { if (!b[s].ok) return false; const int at = plat_squads_add(s, b[s].q, b[s].n); if (at < 0) return false; v.first[s] = at; v.n[s] = b[s].n; v.page[s] = b[s].page; }
			v.gen = gen; v.col = col; v.fx = p->fx; v.fy = p->fy;
		}
		for (int s = 0; s < 4; s++) if (v.n[s] && !plat_squads_ready(v.page[s])) return false;
	}
	for (int s = 0; s < 4; s++) {
		int first = 0, count = 0, page = -1;
		for (Ent *p : vis) {
			const CrystalSeg &v = crysG[(size_t)p->sg].vb;
			if (!v.n[s]) continue;
			if (count && v.page[s] == page && v.first[s] == first + count) { count += v.n[s]; continue; }
			if (count) { plat_squads_draw(s, page, first, count, ox, oy); drawCalls++; }
			first = v.first[s]; count = v.n[s]; page = v.page[s];
		}
		if (count) { plat_squads_draw(s, page, first, count, ox, oy); drawCalls++; }
	}
	return true;
}
void crystalSpinnersRender(float cx, float cy) { // the three depths of every spinner in view: Border (-8498), filler (-8499), spinner (-8500)
	const char *col = spColorName();
	static std::vector<Ent *> vis; vis.clear(); // reused: no allocation per frame
	for (Ent &e : ents) {
		if (e.type != E_SPINNER || e.removed || !e.visible || spinnerIsDust(e) || !spInView(e.fx, e.fy, cx, cy)) continue;
		if (e.sg < 0) crystalCreateSprites(e);
		vis.push_back(&e);
	}
	if (vis.empty()) return;
	static const int qx[4] = {0, 10, 10, 0}, qy[4] = {0, 0, 10, 10};
	int bg = spSubF("danger/crystal/bg_%s%02d", col, 0);
	const bool rainbow = spArea() == 10;
#ifdef SPINNER_VBO
	if (!rainbow) { // (Rainbow: the tints change with time)
		for (Ent *p : vis) { CrystalGfx &g = crysG[(size_t)p->sg]; if (g.fgCol != col) { g.fgCol = col; g.fgSub = spSubF("danger/crystal/fg_%s%02d", col, g.frame); for (int k = 0; k < 4; k++) { char nb[64]; snprintf(nb, sizeof nb, "danger/crystal/o_%s%02d_%d", col, g.frame, k); g.olSub[k] = spSub(nb); } } }
		if (crystalSpinnersBuffered(vis, col, bg, cx, cy)) return;
	}
#endif
	for (Ent *p : vis) { // pass 0, quarter borders: every spinner's pre-merged black sprites back to back (one atlas page), the fillers' borders follow below
		CrystalGfx &g = crysG[(size_t)p->sg];
		if (g.fgCol != col) { g.fgCol = col; g.fgSub = spSubF("danger/crystal/fg_%s%02d", col, g.frame); for (int k = 0; k < 4; k++) { char nb[64]; snprintf(nb, sizeof nb, "danger/crystal/o_%s%02d_%d", col, g.frame, k); g.olSub[k] = spSub(nb); } }
		if (g.olSub[0] < 0 || g.olSub[1] < 0 || g.olSub[2] < 0 || g.olSub[3] < 0) continue;
		float px = floorf(p->fx - cx), py = floorf(p->fy - cy);
		for (int k = 0; k < 4; k++) if (g.q[k]) spPart(g.olSub[k], 0, 0, 16, 16, px - 12.f + (float)qx[k] - 1.f, py - 12.f + (float)qy[k] - 1.f, 0);
	}
	for (int pass = 0; pass < 3; pass++) {
		for (Ent *p : vis) {
			CrystalGfx &g = crysG[(size_t)p->sg];
			float px = floorf(p->fx - cx), py = floorf(p->fy - cy);
			if (g.fgCol != col) { g.fgCol = col; g.fgSub = spSubF("danger/crystal/fg_%s%02d", col, g.frame); for (int k = 0; k < 4; k++) { char nb[64]; snprintf(nb, sizeof nb, "danger/crystal/o_%s%02d_%d", col, g.frame, k); g.olSub[k] = spSub(nb); } }
			int fg = g.fgSub;
			float rOff = (float)(((int)p->fx * 7919 + (int)p->fy * 104729) & 1023) / 1024.f;
			if (pass == 0) { // Border.DrawBorder(spinner) + DrawBorder(filler): every image four more times, Color.Black
				static const float ox[4] = {0.f, 0.f, -1.f, 1.f}, oy[4] = {-1.f, 1.f, 0.f, 0.f};
				const bool pre = g.olSub[0] >= 0 && g.olSub[1] >= 0 && g.olSub[2] >= 0 && g.olSub[3] >= 0;
				for (int o = 0; o < 4; o++) {
					if (!pre) for (int k = 0; k < 4; k++) if (g.q[k]) spPart(fg, qx[k], qy[k], 14, 14, px - 12.f + (float)qx[k] + ox[o], py - 12.f + (float)qy[k] + oy[o], 0x000000FFu);
					for (const SpFiller &f : g.fill) if (bg >= 0) drawSubRot(bg, px + f.ox + ox[o], py + f.oy + oy[o], 12.f, 12.f, 1.f, 1.f, (float)f.rotq * (PC_PI / 2.f), 0x000000FFu);
				}
			} else if (pass == 1) {
				for (const SpFiller &f : g.fill) if (bg >= 0) drawSubRot(bg, px + f.ox, py + f.oy, 12.f, 12.f, 1.f, 1.f, (float)f.rotq * (PC_PI / 2.f), rainbow ? spRainbow(p->fx + f.ox, p->fy + f.oy, rOff) : 0);
			} else {
				for (int k = 0; k < 4; k++) if (g.q[k]) spPart(fg, qx[k], qy[k], 14, 14, px - 12.f + (float)qx[k], py - 12.f + (float)qy[k], rainbow ? spRainbow(p->fx, p->fy, rOff) : 0);
			}
		}
	}
}

// ------------------------------------------------------------------ DustGraphic (DustStaticSpinner.Sprite: ignoreSolids false, autoControlEyes, autoExpandDust)
std::vector<DustG> dustG; static int dustEstablished = 0; // DustEdges.DustGraphicEstabledCounter (reset every frame by DustEdges.Update)

static void dustCreate(Ent &e) { // DustGraphic ctor draws
	e.sg = (int)dustG.size(); dustG.emplace_back(); DustG &d = dustG.back();
	d.rnd.init(e.x * 7919 + e.y * 104729 + e.roomIdx * 31 + 1);
	d.rnd.next(1); d.offset = d.rnd.nextFloat() * 4.f; d.timer = d.rnd.nextFloat();
	float ang = d.rnd.nextFloat(PC_PI * 2.f); d.eyeX = d.targX = cosf(ang); d.eyeY = d.targY = sinf(ang);
	d.eyeIndex = d.rnd.next(128);
	d.ignore = e.type != E_SPINNER; // ignoreSolids: true, autoControlEyes: false -> eyesExist = true, no player following
	if (!d.ignore) { d.eyesExist = d.rnd.nextFloat() < 0.5f; d.eyesFollow = d.rnd.nextFloat() < 0.3f; }
	d.seed = (uint32_t)d.rnd.next(INT_MAX);
	if (e.type == E_TRACKSPIN) { float dx = (float)(e.d.nx - e.d.x), dy = (float)(e.d.ny - e.d.y), l = sqrtf(dx * dx + dy * dy); if (l > 0.f) { dx /= l; dy /= l; } d.eyeX = d.targX = dx; d.eyeY = d.targY = dy; } // DustTrackSpinner ctor: EyeDirection = (End - Start).SafeNormalize()
}
static float dustWait(DustG &d, int phase) { return phase == 0 ? 2.f + d.rnd.nextFloat(1.5f) : phase == 1 ? 0.02f + d.rnd.nextFloat(0.05f) : 0.25f; }
static float spAngleLerp(float a, float b, float t) { float d = fmodf(b - a, 2.f * PC_PI); if (d > PC_PI) d -= 2.f * PC_PI; else if (d < -PC_PI) d += 2.f * PC_PI; return a + d * t; } // Calc.AngleLerp
static void dustTrackEstablish(Ent &e, DustG &d) { // DustTrackSpinner.Establish: when a Solid runs along the whole track the bunny hugs it, its wall-side nodes switch off and the eyes look outwards
	float vx = (float)(e.d.nx - e.d.x), vy = (float)(e.d.ny - e.d.y), len = sqrtf(vx * vx + vy * vy); if (len > 0.f) { vx /= len; vy /= len; }
	float wx = -vy, wy = vx; // val2
	auto hit = [&](float ox, float oy) { int l = (int)(e.fx + ox) - 2, t = (int)(e.fy + oy) - 2; return solidAny(l, t, l + 4, t + 4); };
	bool flag = hit(wx * 4.f, wy * 4.f);
	if (!flag) { wx = -wx; wy = -wy; flag = hit(wx * 4.f, wy * 4.f); }
	if (!flag) return;
	for (int i = 8; (float)i < len && flag; i += 8) flag = flag && hit(wx * 4.f + vx * (float)i, wy * 4.f + vy * (float)i);
	if (!flag) return;
	if (wx < 0.f) { d.nodes[0].enabled = false; d.nodes[2].enabled = false; } // LeftNodes
	else if (wx > 0.f) { d.nodes[1].enabled = false; d.nodes[3].enabled = false; } // RightNodes
	else if (wy < 0.f) { d.nodes[0].enabled = false; d.nodes[1].enabled = false; } // TopNodes
	else if (wy > 0.f) { d.nodes[2].enabled = false; d.nodes[3].enabled = false; } // BottomNodes
	d.outX = -wx; d.outY = -wy; d.posX -= wx; d.posY -= wy;
	float ang = atan2f((float)(e.d.y - e.d.ny), (float)(e.d.x - e.d.nx)), a = spAngleLerp(atan2f(d.outY, d.outX), e.up ? ang + PC_PI : ang, 0.3f); // Up: the port's e.up
	d.eyeX = d.targX = cosf(a); d.eyeY = d.targY = sinf(a);
}
static void dustAddNodes(Ent &e, DustG &d, float cx, float cy) { // AddDustNodesIfInCamera
	if (d.nodesMade || !spInView(e.fx, e.fy, cx, cy) || dustEstablished > 25 || d.established) return;
	DotNetRandom r; r.init((int)(d.seed & 0x7FFFFFFF));
	int ex = (int)e.fx, ey = (int)e.fy; const float k = 0.70710678f;
	static const float axs[4] = {-1.f, 1.f, -1.f, 1.f}, ays[4] = {-1.f, -1.f, 1.f, 1.f};
	for (int n = 0; n < 4; n++) {
		float sx = axs[n] * k, sy = ays[n] * k, vx = 1.f, vy = 1.f; // AddNode(angle, enabled): autoExpandDust spacing
		int nx = axs[n] < 0.f ? -1 : 1, ny = ays[n] < 0.f ? -1 : 1;
		auto blocked = [&](int l, int t) { // Solid or another DustStaticSpinner at the 8x8 rect (this entity is made not collidable for the check)
			if (solidAny(l, t, l + 8, t + 8)) return true;
			for (const Ent &o : ents) if (&o != &e && o.type == E_SPINNER && !o.removed && o.collidable && spinnerIsDust(o) && hazardCircle(o, l, t, l + 8, t + 8, 6, true)) return true;
			return false;
		};
		if (!d.ignore && blocked(ex - 4 + nx * 16, ey - 4 + ny * 4)) vx = 5.f;
		if (!d.ignore && blocked(ex - 4 + nx * 4, ey - 4 + ny * 16)) vy = 5.f;
		DustNode &nd = d.nodes[n]; nd.base = r.next(3); nd.overlay = r.next(3); nd.rot = r.nextFloat(PC_PI * 2.f); nd.ax = sx * vx; nd.ay = sy * vy;
		int rl = axs[n] < 0.f ? ex - 8 : ex, rt = ays[n] < 0.f ? ey - 8 : ey;
		nd.enabled = d.ignore || !solidAny(rl, rt, rl + 8, rt + 8); // ignoreSolids false: enabled when no Solid in the 8x8 corner rect
	}
	if (d.nodes[0].enabled || d.nodes[2].enabled) d.posX -= 1.f;
	if (d.nodes[1].enabled || d.nodes[3].enabled) d.posX += 1.f;
	if (d.nodes[0].enabled || d.nodes[1].enabled) d.posY -= 1.f;
	if (d.nodes[2].enabled || d.nodes[3].enabled) d.posY += 1.f;
	int cnt = 0; for (const DustNode &nd : d.nodes) if (nd.enabled) cnt++;
	d.eyesRot = cnt < 4;
	if (!d.ignore && d.eyesExist && d.eyesRot) { // autoControlEyes: eyeLookRange from the enabled corners
		float lx = 0.f, ly = 0.f;
		for (int n = 0; n < 4; n++) if (d.nodes[n].enabled) { lx += axs[n] * k; ly += ays[n] * k; }
		if (cnt > 0) { lx /= (float)cnt; ly /= (float)cnt; float len = sqrtf(lx * lx + ly * ly); if (len > 0.f) { lx /= len; ly /= len; } }
		d.lookX = lx; d.lookY = ly; d.eyeX = d.targX = lx; d.eyeY = d.targY = ly;
	}
	if (d.eyesExist) { d.blinkWait = dustWait(d, 0); d.blinkPhase = 0; d.blinking = true; }
	dustEstablished++; d.established = true; d.nodesMade = true;
	if (e.type == E_TRACKSPIN) dustTrackEstablish(e, d);
}
void dustOnHitPlayer(Ent &e) { // DustStaticSpinner.OnPlayer -> DustGraphic.OnHitPlayer (not while Assists.Invincible: no assist mode in the port)
	if (assists().Invincible) return; // DustGraphic.OnHitPlayer: !Assists.Invincible
	if (e.sg < 0 || (e.type != E_SPINNER && e.type != E_ROTSPIN && e.type != E_TRACKSPIN) || !spinnerIsDust(e)) return;
	DustG &d = dustG[(size_t)e.sg]; d.shakeTimer = 0.6f;
	if (d.eyesExist) { d.blinking = false; d.leftEye = d.rightEye = true; d.dead = true; }
}
void spinnersClear() { crysG.clear(); dustG.clear(); plat_squads_reset(false); }
void spinnersUpdate(float cx, float cy) { // DustEdges.Update (counter reset) + DustGraphic.Update for every dust spinner of the room
	dustEstablished = 0;
	dustEdgesUpdate();
	for (Ent &e : ents) {
		if ((e.type != E_SPINNER && e.type != E_ROTSPIN && e.type != E_TRACKSPIN) || e.removed || !spinnerIsDust(e)) continue;
		if (e.sg < 0) dustCreate(e);
		DustG &d = dustG[(size_t)e.sg];
		if (e.type == E_ROTSPIN && e.active) { // DustRotateSpinner.Update (Moving): the eyes look along the orbit, a smoke puff every 0.02 s
			float a = lerpf(4.712389f, -(float)M_PI / 2, e.pct) + PC_PI / 2.f * ((e.d.flags & 1) ? 1.f : -1.f);
			d.eyeX = d.targX = cosf(a); d.eyeY = d.targY = sinf(a);
			if (sceneOnInterval(0.02f)) pEmitN(PS_BG, PT_DustStaticSpinner_P_Move, 1, e.fx, e.fy, 4.f, 4.f);
		}
		if (e.type == E_TRACKSPIN && e.active && e.pause < 0.f && sceneOnInterval(0.02f)) pEmitN(PS_BG, PT_DustStaticSpinner_P_Move, 1, e.fx, e.fy, 4.f, 4.f); // DustTrackSpinner.Update
		d.timer += DT * 0.6f;
		bool inView = spInView(e.fx, e.fy, cx, cy);
		if (d.shakeTimer > 0.f) {
			d.shakeTimer -= DT;
			if (d.shakeTimer <= 0.f) d.shakeX = d.shakeY = 0.f;
			else { d.shakeClock += DT; if (fmodf(d.shakeClock, 0.05f) < DT) { d.shakeX = (float)(d.rnd.next(3) - 1); d.shakeY = (float)(d.rnd.next(3) - 1); } } // Scene.OnInterval(0.05) -> Random.ShakeVector
		}
		if (d.eyesExist) {
			if ((d.eyeX != d.targX || d.eyeY != d.targY) && inView) {
				if (!d.eyesRot) { // Calc.Approach(Vector2, Vector2, 12 * DT)
					float dx = d.targX - d.eyeX, dy = d.targY - d.eyeY, len = sqrtf(dx * dx + dy * dy), step = 12.f * DT;
					if (len <= step) { d.eyeX = d.targX; d.eyeY = d.targY; } else { d.eyeX += dx / len * step; d.eyeY += dy / len * step; }
				} else {
					float a = atan2f(d.eyeY, d.eyeX), t = atan2f(d.targY, d.targX), diff = fmodf(t - a + 3.f * PC_PI, 2.f * PC_PI) - PC_PI, step = 8.f * DT;
					if (fabsf(diff) <= step) { d.eyeX = d.targX; d.eyeY = d.targY; } else { a += diff > 0.f ? step : -step; d.eyeX = cosf(a); d.eyeY = sinf(a); }
				}
			}
			if (d.eyesFollow && inView && !player.dead) {
				float dx = (float)player.x - e.fx, dy = (float)player.y - e.fy, len = sqrtf(dx * dx + dy * dy);
				if (len > 0.f) { dx /= len; dy /= len; } else dx = dy = 0.f;
				if (d.eyesRot) {
					float t = atan2f(dy, dx), a = atan2f(d.lookY, d.lookX), diff = fmodf(t - a + 3.f * PC_PI, 2.f * PC_PI) - PC_PI, step = PC_PI / 4.f;
					a = fabsf(diff) <= step ? t : a + (diff > 0.f ? step : -step);
					d.targX = cosf(a); d.targY = sinf(a);
				} else { d.targX = dx; d.targY = dy; }
			}
			if (d.blinking) { // BlinkRoutine: 2+rand(1.5) s, left eye off; 0.02+rand(0.05), right eye off; 0.25 s, both on
				d.blinkWait -= DT;
				if (d.blinkWait <= 0.f) {
					if (d.blinkPhase == 0) { d.leftEye = false; d.blinkPhase = 1; }
					else if (d.blinkPhase == 1) { d.rightEye = false; d.blinkPhase = 2; }
					else { d.leftEye = d.rightEye = true; d.blinkPhase = 0; }
					d.blinkWait = dustWait(d, d.blinkPhase);
				}
			}
		}
		if (!d.nodesMade && !d.established) { dustAddNodes(e, d, cx, cy); continue; }
		for (DustNode &nd : d.nodes) nd.rot += DT * 0.5f;
	}
}
// the dust creature sub ids, resolved once (they used to go through snprintf + a std::map<std::string> lookup, 11 times per bunny per frame; the ids are fixed once the atlas is loaded)
struct DustSubs { int base[3] = {-1, -1, -1}, overlay[3] = {-1, -1, -1}, center = -1, eyes[3] = {-1, -1, -1}, temple[3] = {-1, -1, -1}, dead = -1; size_t stamp = 0; };
static const DustSubs &dustSubs() {
	static DustSubs ds;
	if (ds.stamp != atlasSubCount + 1 && atlasSubCount) {
		for (int i = 0; i < 3; i++) { ds.base[i] = spSubF("danger/dustcreature/%s%02d", "base", i); ds.overlay[i] = spSubF("danger/dustcreature/%s%02d", "overlay", i); ds.eyes[i] = spSubF("danger/dustcreature/%s%02d", "eyes", i); ds.temple[i] = spSubF("danger/dustcreature/%s%02d", "templeeyes", i); }
		ds.center = spSubF("danger/dustcreature/%s%02d", "center", 0); ds.dead = spSub("danger/dustcreature/deadEyes"); ds.stamp = atlasSubCount + 1;
	}
	return ds;
}
int dustBaseSub(int i) { return i >= 0 && i < 3 ? dustSubs().base[i] : -1; } // TriggerSpikes.RenderSpikes (entities/render_misc.cpp): the same bunny base images
static void dustBodyRender(const Ent &e, float cx, float cy) { // DustGraphic.Render: the nodes and the centre
	const DustSubs &ds = dustSubs();
	const DustG &d = dustG[(size_t)e.sg];
	float rx = e.fx + d.posX + d.shakeX - cx, ry = e.fy + d.posY + d.shakeY - cy;
	for (const DustNode &nd : d.nodes) {
		if (!nd.enabled) continue;
		int b = ds.base[nd.base], o = ds.overlay[nd.overlay];
		if (b >= 0) drawSubRot(b, rx + nd.ax, ry + nd.ay, subs[(size_t)b].w * 0.5f, subs[(size_t)b].h * 0.5f, 1.f, 1.f, nd.rot, 0);
		if (o >= 0) drawSubRot(o, rx + nd.ax, ry + nd.ay, subs[(size_t)o].w * 0.5f, subs[(size_t)o].h * 0.5f, 1.f, 1.f, -nd.rot, 0);
	}
	int c = ds.center;
	if (c >= 0) drawSubRot(c, rx, ry, subs[(size_t)c].w * 0.5f, subs[(size_t)c].h * 0.5f, 1.f, 1.f, d.timer, 0);
}
// ---- DustEdges
static int deTarget = -2; static std::vector<uint32_t> deBuf; static uint8_t deNoise[2][128 * 72]; static bool deNoiseMade = false;
static float deEase = 0.f, deFromX = 0.f, deFromY = 0.f, deToX = 0.f, deToY = 0.f; static int deFrom = 0; // noiseEase, noiseFromPos, noiseToPos, which noise is "From"
void dustEdgesUpdate() { // DustEdges.Update (Tags.Global | TransitionUpdate)
	deEase = approach(deEase, 1.f, DT);
	if (deEase == 1.f) { deFrom ^= 1; deFromX = deToX; deFromY = deToY; deToX = prFloat(); deToY = prFloat(); deEase = 0.f; } // swap the textures, new noiseToPos
}
static float deSample(const uint8_t *n, float u, float v) { // the noise sampler (linear, wrap)
	float x = u * 128.f - 0.5f, y = v * 72.f - 0.5f; int x0 = (int)floorf(x), y0 = (int)floorf(y); float fx = x - (float)x0, fy = y - (float)y0;
	auto t = [&](int a, int b) { a = ((a % 128) + 128) % 128; b = ((b % 72) + 72) % 72; return (float)n[b * 128 + a] / 255.f; };
	return (t(x0, y0) * (1 - fx) + t(x0 + 1, y0) * fx) * (1 - fy) + (t(x0, y0 + 1) * (1 - fx) + t(x0 + 1, y0 + 1) * fx) * fy;
}
// the 3 edge colours (DustStyles.EdgeColors): style 3 (and the default), style 5
static const float DE_C3[3][3] = {{0xf2 / 255.f, 0x5a / 255.f, 0x10 / 255.f}, {1.f, 0.f, 0.f}, {0xf2 / 255.f, 0x10 / 255.f, 0x67 / 255.f}};
static const float DE_C5[3][3] = {{0x24 / 255.f, 0x5e / 255.f, 0xbb / 255.f}, {0x17 / 255.f, 0xa0 / 255.f, 1.f}, {0x17 / 255.f, 0xa0 / 255.f, 1.f}};
// CPU pass: deBuf (the silhouettes, premultiplied) -> out
static void dustEdgesCpu(float fcx, float fcy, const float (*col)[3], std::vector<uint32_t> &out) {
	out.assign(320 * 180, 0u);
	float fromX = deFromX + fcx / 320.f, fromY = deFromY + fcy / 180.f, toX = deToX + fcx / 320.f, toY = deToY + fcy / 180.f;
	const uint8_t *nf = deNoise[deFrom], *nt = deNoise[deFrom ^ 1];
	auto A = [&](int x, int y) -> uint32_t { x = x < 0 ? 0 : x > 319 ? 319 : x; y = y < 0 ? 0 : y > 179 ? 179 : y; return deBuf[(size_t)y * 320 + x] & 0xFFu; }; // PointClamp
	for (int y = 0; y < 180; y++) for (int x = 0; x < 320; x++) {
		uint32_t a = std::max(std::max(A(x, y - 1), A(x, y + 1)), std::max(A(x - 1, y), A(x + 1, y)));
		if (!a) continue;
		float u = ((float)x + 0.5f) / 320.f, v = ((float)y + 0.5f) / 180.f;
		auto fr = [](float t) { return t - floorf(t); };
		float n = deSample(nf, fr(u + 1.f + fromX), fr(v + 1.f + fromY)) * (1.f - deEase) + deSample(nt, fr(u + 1.f + toX), fr(v + 1.f + toY)) * deEase;
		int i = (int)floorf(n * 3.f);
		float r = 0.f, g = 0.f, b = 0.f; if (i >= 0 && i < 3) { r = col[i][0]; g = col[i][1]; b = col[i][2]; } // i == 3 (n == 1) keeps the shader's leftover: treated as black
		float k = (float)a / 255.f;
		out[(size_t)y * 320 + x] = ((uint32_t)(r * k * 255.f + 0.5f) << 24) | ((uint32_t)(g * k * 255.f + 0.5f) << 16) | ((uint32_t)(b * k * 255.f + 0.5f) << 8) | a; // premultiplied
	}
}
// GPU pass (default; deGpuOn): deTarget holds the silhouettes. T1 := the 4-neighbour max (MAX blends of the four shifted copies; the one-pixel border has no clamped neighbour, so a silhouette
// that touches the screen edge is one pixel short there); T0 := noise in alpha (the two 128 x 128 textures blended by ease, linear + repeat) and the max in rgb; T1.rgb := the palette colour of floor(n * 3)
// times the max, built from three additive layers whose bands come from the alpha test (n8 >= 85, n8 >= 170: exactly n * 3 >= 1, 2). The noise texture is 128 x 128 (the target textures must be a power of two;
// the original 128 x 72 is random anyway): the same noise statistics, not the same pixels. n is rounded to 8 bits before the step, so only pixels at a band edge can differ from the CPU pass.
static int deT1 = -2, deNoiseTex[2] = {-1, -1}; bool deGpuOn = true;
static bool dustGpuInit() {
	if (deT1 >= 0 && deNoiseTex[0] >= 0 && deNoiseTex[1] >= 0) return true;
	if (deT1 == -1) return false;
	deT1 = plat_rt_create(320, 180);
	if (deT1 >= 0) for (int k = 0; k < 2; k++) {
		static std::vector<uint8_t> px; px.assign(128 * 128 * 4, 0); uint32_t s = 0x2545F491u * (uint32_t)(k + 1);
		for (int q = 0; q < 128 * 128; q++) { s = s * 1664525u + 1013904223u; px[(size_t)q * 4 + 3] = (uint8_t)((s >> 16) % 255u); } // alpha = the noise (0..254)
		deNoiseTex[k] = plat_fxtex_create(128, 128, px.data()); if (deNoiseTex[k] < 0) break; plat_fxtex_wrap(deNoiseTex[k]);
	}
	if (deT1 < 0 || deNoiseTex[0] < 0 || deNoiseTex[1] < 0) { if (deT1 >= 0) plat_rt_free(deT1); for (int k = 0; k < 2; k++) if (deNoiseTex[k] >= 0) plat_fxtex_free(deNoiseTex[k]); deT1 = -1; deNoiseTex[0] = deNoiseTex[1] = -1; game_log("dust edges: no GPU targets, CPU pass"); return false; }
	return true;
}
static void dustEdgesGpu(float fcx, float fcy, const float (*col)[3], const float *noiseU = nullptr) {
	plat_rt_set(deT1); plat_rt_clear(0x00000000u);
	plat_rt_max_shift(deTarget, 1, 0); plat_rt_max_shift(deTarget, -1, 0); plat_rt_max_shift(deTarget, 0, 1); plat_rt_max_shift(deTarget, 0, -1);
	float fromX = deFromX + fcx / 320.f, fromY = deFromY + fcy / 180.f, toX = deToX + fcx / 320.f, toY = deToY + fcy / 180.f;
	if (noiseU) { fromX = noiseU[0]; fromY = noiseU[1]; toX = noiseU[2]; toY = noiseU[3]; }
	plat_rt_set(deTarget); plat_rt_clear(0x00000000u);
	plat_rt_dust_noise(deNoiseTex[deFrom], fromX, fromY * (72.f / 128.f), deNoiseTex[deFrom ^ 1], toX, toY * (72.f / 128.f), deEase);
	plat_rt_copy_rgb(deT1);
	plat_rt_set(deT1); plat_rt_dust_rgb_zero();
	plat_rt_dust_add(deTarget, col[0][0], col[0][1], col[0][2], false, -1);
	for (int band = 1; band <= 2; band++) { // layer: the colour change at n8 >= 85 * band, split into its positive and negative parts
		float d[3]; for (int c = 0; c < 3; c++) d[c] = col[band][c] - col[band - 1][c];
		int ref = 85 * band;
		plat_rt_dust_add(deTarget, d[0] > 0 ? d[0] : 0.f, d[1] > 0 ? d[1] : 0.f, d[2] > 0 ? d[2] : 0.f, false, ref);
		plat_rt_dust_add(deTarget, d[0] < 0 ? -d[0] : 0.f, d[1] < 0 ? -d[1] : 0.f, d[2] < 0 ? -d[2] : 0.f, true, ref);
	}
	plat_rt_set(-1);
}
void dustEdgesRender(float cx, float cy) { // DustEdges.BeforeRender + Render
	if (!fxPassOn(FXP_DUSTEDGES)) return;
	bool any = false;
	for (const Ent &e : ents) if (!e.removed && e.visible && ((e.sg >= 0 && (e.type == E_SPINNER || e.type == E_ROTSPIN || e.type == E_TRACKSPIN) && spinnerIsDust(e)) || trigSpikesHasDust(e))) { any = true; break; }
	if (!any) return;
	if (deTarget == -2) { deTarget = plat_rt_create(320, 180); if (deTarget < 0) { deTarget = -1; game_log("dust edges: no render target"); } }
	if (deTarget < 0) return;
	if (!deNoiseMade) { deNoiseMade = true; for (int k = 0; k < 2; k++) for (uint8_t &f : deNoise[k]) f = (uint8_t)(prFloat() * 255.f); } // CreateTextures: Color(NextFloat(), 0, 0, 0)
	plat_rt_set(deTarget); plat_rt_clear(0x00000000);
	for (const Ent &e : ents) { // DustEdge.RenderDust of every visible owner
		if (e.removed || !e.visible) continue;
		if (e.sg >= 0 && (e.type == E_SPINNER || e.type == E_ROTSPIN || e.type == E_TRACKSPIN) && spinnerIsDust(e) && spInView(e.fx, e.fy, cx, cy)) dustBodyRender(e, cx, cy);
		else if (trigSpikesHasDust(e)) trigSpikesRenderDust(e, cx, cy);
	}
	const float (*col)[3] = spArea() == 5 ? DE_C5 : DE_C3;
	float fcx = floorf(cx), fcy = floorf(cy);
	if (fxPassApprox(FXP_DUSTEDGES)) { // Approximate (EFFECTS.md): the silhouettes four times, one pixel off in each direction, in one flat colour; no noise, no scratch target
		plat_rt_set(-1);
		float c[3]; for (int k = 0; k < 3; k++) c[k] = 0.28f * col[0][k] + 0.44f * col[1][k] + 0.28f * col[2][k]; // about how often the noise picks each palette colour
		static const int d[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
		for (const auto &o : d) plat_rt_blit_flat(deTarget, fcx - cx + (float)o[0], fcy - cy + (float)o[1], 320.f, 180.f, c[0], c[1], c[2]);
		return;
	}
	if (deGpuOn && dustGpuInit()) {
		dustEdgesGpu(fcx, fcy, col);
		plat_rt_blit(deT1, RT_BLIT_OVER, fcx - cx, fcy - cy, 320.f, 180.f); // ResortDust drawn at the floored camera
		return;
	}
	deBuf.resize(320 * 180);
	if (!plat_rt_read_current() || !plat_rt_read(deTarget, deBuf.data())) { plat_rt_set(-1); return; } // no GPU pass and no current read-back (3DS): no edges (not the bare silhouettes)
	static std::vector<uint32_t> out;
	dustEdgesCpu(fcx, fcy, col, out);
	plat_rt_write(deTarget, out.data());
	plat_rt_set(-1);
	plat_rt_blit(deTarget, RT_BLIT_OVER, fcx - cx, fcy - cy, 320.f, 180.f); // ResortDust drawn at the floored camera
}
// host dev (DUSTSELF=1): random silhouettes and a ramp noise (a function of x only, so the 128 x 72 and 128 x 128 textures agree), GPU pass against CPU pass
void dustSelfTest() {
	deGpuOn = true;
	if (deTarget == -2) deTarget = plat_rt_create(320, 180);
	if (deTarget < 0 || !dustGpuInit()) { printf("dust selftest: no targets\n"); return; }
	for (int k = 0; k < 2; k++) { static std::vector<uint8_t> px; px.assign(128 * 128 * 4, 0); for (int y = 0; y < 128; y++) for (int x = 0; x < 128; x++) px[((size_t)y * 128 + x) * 4 + 3] = (uint8_t)((x * 255) / 128 + k * 0); plat_rt_free(-1); if (deNoiseTex[k] >= 0) plat_fxtex_free(deNoiseTex[k]); deNoiseTex[k] = plat_fxtex_create(128, 128, px.data()); plat_fxtex_wrap(deNoiseTex[k]);
		for (int y = 0; y < 72; y++) for (int x = 0; x < 128; x++) deNoise[k][y * 128 + x] = (uint8_t)((x * 255) / 128); }
	deNoiseMade = true; deEase = 0.37f; deFrom = 0; deFromX = 0.21f; deFromY = 0.3f; deToX = 0.66f; deToY = 0.7f;
	uint32_t s = 99u; auto r = [&]() { s = s * 1664525u + 1013904223u; return s >> 8; };
	plat_rt_set(deTarget); plat_rt_clear(0x00000000u);
	for (int i = 0; i < 60; i++) rect((float)(int)(r() % 300), (float)(int)(r() % 165), (float)(2 + r() % 18), (float)(2 + r() % 14), 0xFFFFFFFFu);
	plat_rt_set(-1);
	deBuf.resize(320 * 180); plat_rt_read(deTarget, deBuf.data());
	for (int area = 0; area < 2; area++) {
		const float (*col)[3] = area ? DE_C5 : DE_C3; float fcx = 40.f, fcy = 70.f;
		static std::vector<uint32_t> A, B; dustEdgesCpu(fcx, fcy, col, A);
		plat_rt_write(deTarget, deBuf.data()); // the GPU pass reuses the silhouette target for its noise: put the silhouettes back
		dustEdgesGpu(fcx, fcy, col); B.assign(320 * 180, 0u); plat_rt_read(deT1, B.data());
		{ long cols[8] = {0}; for (size_t i = 0; i < A.size(); i++) if (A[i] != B[i]) cols[(i % 320) * 8 / 320]++; printf("  differing px per 1/8 of the width:"); for (int k = 0; k < 8; k++) printf(" %ld", cols[k]); printf("\n"); }
		long nz = 0, dif = 0, big = 0, onlyC = 0, onlyG = 0; int mx = 0;
		for (size_t i = 0; i < A.size(); i++) {
			if (A[i]) nz++; if ((A[i] & 255u) == 0 && (B[i] & 255u) != 0) onlyG++; if ((A[i] & 255u) != 0 && (B[i] & 255u) == 0) onlyC++;
			int d = 0; for (int sh = 0; sh < 32; sh += 8) d = std::max(d, abs((int)((A[i] >> sh) & 255u) - (int)((B[i] >> sh) & 255u)));
			if (d) dif++; if (d > 4) big++; mx = std::max(mx, d);
		}
		printf("dust selftest (style %d): CPU px %ld | differing %ld | >4: %ld | max diff %d | CPU-only %ld | GPU-only %ld\n", area ? 5 : 3, nz, dif, big, mx, onlyC, onlyG);
	}
}
void dustRender(const Ent &e, float cx, float cy) { // DustGraphic.Render (depth -50) + Eyeballs.Render (depth -51)
	if (e.sg < 0 || !spInView(e.fx, e.fy, cx, cy)) return;
	const DustSubs &ds = dustSubs();
	const DustG &d = dustG[(size_t)e.sg];
	float rx = e.fx + d.posX + d.shakeX - cx, ry = e.fy + d.posY + d.shakeY - cy;
	dustBodyRender(e, cx, cy);
	if (d.eyesExist && d.nodesMade) { // Eyeballs: DustStyles.Get (Area 3 / default: red, "eyes"; Area 5: 245ebb, "templeeyes")
		int es = d.dead ? ds.dead : spArea() == 5 ? ds.temple[d.eyeIndex % 3] : ds.eyes[d.eyeIndex % 3];
		if (es < 0) return;
		float nx = -d.eyeY, ny = d.eyeX, nl = sqrtf(nx * nx + ny * ny); if (nl > 0.f) { nx /= nl; ny /= nl; }
		uint32_t col = spArea() == 5 ? 0x245EBBFFu : 0xFF0000FFu; float w = subs[(size_t)es].w * 0.5f, h = subs[(size_t)es].h * 0.5f;
		plat_tint_mode(true); // MTexture.DrawCentered(position, Color): the colour multiplies the texture
		if (d.leftEye) drawSub(es, rx + d.eyeX * 5.f + nx * 3.f, ry + d.eyeY * 5.f + ny * 3.f, w, h, 1.f, 1.f, col);
		if (d.rightEye) drawSub(es, rx + d.eyeX * 5.f - nx * 3.f, ry + d.eyeY * 5.f - ny * 3.f, w, h, 1.f, 1.f, col);
		plat_tint_mode(false);
	}
}

// DustTrackSpinner.OnTrackEnd (called by updateTrackSpinner after Up flipped): the eyes turn to look along / outwards from the track, EyeFlip flips
void dustTrackEnd(Ent &e) {
	if (e.sg < 0 || e.type != E_TRACKSPIN || !spinnerIsDust(e)) return;
	DustG &d = dustG[(size_t)e.sg];
	float ang = atan2f((float)(e.d.y - e.d.ny), (float)(e.d.x - e.d.nx)), a;
	if (d.outX != 0.f || d.outY != 0.f) a = spAngleLerp(atan2f(d.outY, d.outX), e.up ? ang + PC_PI : ang, 0.3f);
	else { a = e.up ? ang + PC_PI : ang; d.eyeFlip = -d.eyeFlip; }
	d.targX = cosf(a); d.targY = sinf(a);
}
