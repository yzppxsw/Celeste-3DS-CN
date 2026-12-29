// distort.cpp - Distort.Render (anxiety / gamerate / water) and DisplacementRenderer (bursts) of Celeste 1.4.0.0. COSMETIC (FXP_DISTORT).
//
// Original: DisplacementRenderer.BeforeRender clears GameplayBuffers.Displacement to (0.5, 0.5, 0, 1) and draws the bursts (util/displacementcircle, White * alpha, scaled);
// Distort.Render draws the Gameplay buffer over the Level buffer through Distort.fx (decoded from Effects/Distort.xnb, ps_2_0), technique "Displace" (bursts / HeatWave only)
// or "Distort" (anxiety > 0 or gamerate < 1):
//   map = displacement(uv); b = map.b
//   uv'.x = uv.x + (map.r * 2 - 1) * 0.044 + sin(frac(((uv.y * 180 + waterCameraY) * 0.3 - b * waterSine) / 2pi + 0.5) * 2pi - pi) * 2 * waterAlpha(c) * 0.004 * ceil(b) ... as decoded:
//   offX = sin(angle) * waterAlpha * 0.004 * ceil(b); uv'.y = uv.y + (map.g * 2 - 1) * 0.078          (angle = frac(((uv.y * 180 + camY) * 0.3 - b * waterSine) * 0.159155 + 0.5) * 2pi - pi)
//   Displace: out = gameplay(uv')
//   Distort:  d = |uv' - anxietyOrigin| * anxiety * 0.04; C = gp(uv'), L = gp(uv' - (d, 0)), R = gp(uv' + (d, 0));
//             rgb = (R.r, C.g, L.b), alpha = L.a; gray = 0.59 * C.g + 0.3 * R.r + 0.11 * L.b; out = rgb + k * (gray - rgb)
// A texture lookup at a computed address has no 3DS GPU equivalent: on the GPU the gather is runs of copies (rect inputs) and a mesh over a copy of the target (bursts, eyeball circle, anxiety), without read-backs.
// The per-pixel CPU pass over plat_rt_read / plat_rt_write (point sampling, clamped) is left as the fallback where this frame's pixels can be read. UNCERTAIN: k (the desaturation amount) comes out of the effect's pre-shader from `gamerate` (not decoded: PRSI block); 1 - gamerate is used.
// HeatWave.RenderDisplacement (the Core heat haze) is ported: while heat > 0 the displacement map is cleared to (0.5, 0.5, 0.1) instead of (0.5, 0.5, 0) (the Draw.Rect covers the whole view), WaterSine = timer * 16 * WaterSineDirection, WaterAlpha = heat * 0.5.
// The original also runs the Displace pass while a HeatWave exists with heat 0: with b = 0 and r = g = 0.5 that is the identity, so the port skips it (same picture, no CPU cost).
// Burst.WorldClipCollider: the burst texture is clipped to the collider bounds + padding (clipEnt / clipPad).
// Cost: only while a burst / anxiety / gamerate effect is active; ~62 k pixels, sin() only where map.b > 0 (never without HeatWave): estimate ~6 ms (not measured).
#include "game_internal.h"

static int dsMap = -2, dsTex = -2, dsIdle = 0; static bool dsFailed = false; // dsTimer = DisplacementRenderer.timer (fxlevel.cpp)
// DisplacementRenderHook feeders (DisplacementRenderer.HasDisplacement is true while any exists): WaterFall (8 x height, (0.5, 0.5, 0.8)), BigWaterfall (RenderPosition x width x height,
// (0.5, 0.5, 1)), Water (the cells of its grid that no Solid covers, (0.5, 0.5, 0.25); the grid is built on the first frame it is needed, the original builds it in Awake), RumbleTrigger
// (a sine of 8 px columns while rumble > 0 and ScreenShake is not Off), TempleMirrorPortal (once Activate runs; 0.25 * DistortionFade * bufferAlpha).
// TempleBigEyeballShockwave: util/displacementcirclehollow (fx.bin) left half, scale (0.9, 1.5), alpha 0.8 * distortionAlpha.
static int dsHollow = -2; // util/displacementcirclehollow, its left half (TempleBigEyeballShockwave.distortionTexture = GetSubtexture(0, 0, Width / 2, Height))
std::map<int, std::vector<char>> dsWaterGrid; static int dsWaterGridRoom = -1;
static bool dispHooksPresent() {
	for (const Ent &e : ents) {
		if (e.removed) continue;
		if (e.type == E_WATERFALL || e.type == E_BIGWATERFALL || e.type == E_WATER || e.type == E_RUMBLETRIG || e.type == E_EYESHOCK) return true;
	}
	return mpSwirlOn;
}
static inline uint32_t dsCol(float r, float g, float b) { auto q = [](float v) { return (uint32_t)(fminf(fmaxf(v, 0.f), 1.f) * 255.f + 0.5f); }; return (q(r) << 24) | (q(g) << 16) | (q(b) << 8) | 0xFFu; }
static uint32_t *dsCpuMapOut = nullptr; // set: dispHooksRender fills this CPU copy of the Displacement map (premultiplied 0xRRGGBBAA, the Gameplay target's size and rows) instead of drawing into the target
static void dsRectOut(float x, float y, float w, float h, uint32_t col) {
	if (!dsCpuMapOut) { rect(x, y, w, h, col); return; }
	int x0 = std::max(0, (int)ceilf(x - 0.5f)), x1 = std::min(VIEW_W, (int)ceilf(x + w - 0.5f)), y0 = std::max(0, (int)ceilf(y + (float)LG_TOP - 0.5f)), y1 = std::min(LG_H, (int)ceilf(y + h + (float)LG_TOP - 0.5f)); // the pixel centres inside the rect
	for (int yy = y0; yy < y1; yy++) for (int xx = x0; xx < x1; xx++) dsCpuMapOut[(size_t)yy * VIEW_W + xx] = col;
}
static void dispHooksRender(float cx, float cy) {
	if (dsWaterGridRoom != curRoom) { dsWaterGrid.clear(); dsWaterGridRoom = curRoom; }
	for (size_t i = 0; i < ents.size(); i++) {
		const Ent &e = ents[i]; if (e.removed) continue;
		switch (e.type) {
		case E_WATERFALL: if (e.aux >= 0 && e.aux < (int)wfd.size()) dsRectOut((float)e.x - cx, (float)e.y - cy, 8.f, wfd[e.aux].height, dsCol(0.5f, 0.5f, 0.8f)); break;
		case E_BIGWATERFALL: if (e.aux >= 0 && e.aux < (int)bwfd.size()) {
			float valx = (float)e.x + (float)e.w * 0.5f - (cx + 160.f), sx = e.up ? (float)e.x + valx * 0.2f : (float)e.x - valx * 0.6f; // RenderPosition (as decoBigWaterfallDraw)
			dsRectOut(sx - cx, (float)e.y - cy, (float)e.w, (float)e.h, dsCol(0.5f, 0.5f, 1.f)); } break;
		case E_WATER: {
			int gw = e.w / 8, gh = e.h / 8; if (gw <= 0 || gh <= 0) break;
			auto it = dsWaterGrid.find((int)i);
			if (it == dsWaterGrid.end()) { std::vector<char> g((size_t)gw * gh); for (int a = 0; a < gw; a++) for (int b = 0; b < gh; b++) g[(size_t)a * gh + b] = solidFirst(e.x + a * 8, e.y + b * 8, e.x + a * 8 + 8, e.y + b * 8 + 8) == -1; it = dsWaterGrid.emplace((int)i, std::move(g)).first; } // !CollideCheck<Solid>
			const std::vector<char> &g = it->second; uint32_t col = dsCol(0.5f, 0.5f, 0.25f);
			for (int a = 0; a < gw; a++) {
				if (g[(size_t)a * gh]) dsRectOut((float)(e.x + a * 8) - cx, (float)e.y + 3.f - cy, 8.f, 5.f, col);
				for (int b = 1; b < gh; b++) if (g[(size_t)a * gh + b]) { int k = 1; while (b + k < gh && g[(size_t)a * gh + b + k]) k++; dsRectOut((float)(e.x + a * 8) - cx, (float)(e.y + b * 8) - cy, 8.f, (float)(k * 8), col); b += k - 1; }
			}
		} break;
		case E_RUMBLETRIG: if (e.aux >= 0 && e.aux < (int)rumbleData.size() && rumbleData[e.aux].rumble > 0.f && settings.ScreenShake != 0) {
			float rm = rumbleData[e.aux].rumble; int a = (int)(cx / 8.f) - 1, b = (int)((cx + 320.f) / 8.f) + 1;
			for (int c = a; c <= b; c++) dsRectOut((float)(c * 8) - cx, -2.f, 8.f, 184.f, dsCol(0.5f, 0.5f + sinf(sceneTime * 60.f + (float)c * 0.4f) * 0.06f * rm, 0.f));
		} break;
		case E_EYESHOCK: { // distortionTexture.DrawCentered(Position, White * 0.8 * distortionAlpha, scale (0.9, 1.5))
			if (dsHollow == -2) { dsHollow = -1; const FxImg *h = fxFind("util/displacementcirclehollow"); if (h && h->w >= 2) { int hw = h->w / 2; std::vector<uint8_t> cp((size_t)hw * h->h * 4); for (int y = 0; y < h->h; y++) memcpy(&cp[(size_t)y * hw * 4], h->px + (size_t)y * h->w * 4, (size_t)hw * 4); dsHollow = plat_fxtex_create(hw, h->h, cp.data()); } }
			const FxImg *h = fxFind("util/displacementcirclehollow"); if (dsHollow < 0 || !h) break;
			float w = (float)(h->w / 2) * 0.9f, hh = (float)h->h * 1.5f; if (!dsCpuMapOut) plat_fxtex_draw(dsHollow, e.fx - cx - w * 0.5f, e.fy - cy - hh * 0.5f, w, hh, 0.8f * e.pct);
		} break;
		default: break;
		}
	}
	if (mpSwirlOn) { for (const Ent &e : ents) if (e.type == E_PORTAL && !e.removed) { dsRectOut((float)e.x - 60.f - cx, (float)e.y - 32.f - cy, 120.f, 64.f, dsCol(0.5f, 0.5f, 0.25f * mpDistortionFade * mpBufAlpha)); break; } }
}
// DisplacementRenderer.BeforeRender runs every frame in the original and Distort.Render applies the map whenever it exists. The bursts (AddBurst: dream-dash / footstep ripples, vanish shockwaves,
// checkpoints) are gameplay-visible and run WITHOUT the cosmetic switch, only while a burst exists (a few tenths of a second each); the screen-wide anxiety / game-rate / water / HeatWave /
// render-hook inputs stay behind FXP_DISTORT (heavy, EFFECTS.md).
bool distortWanted() {
	if (dsFailed) return false;
	bool sw = fxPassOn(FXP_DISTORT);
	if (!(!dispBursts.empty() || (sw && (distortAnxiety > 0.f || distortGameRate < 1.f || heatWaveDisplacing() || dispHooksPresent())))) return false;
	return fxFind("util/displacementcircle") != nullptr;
}
static void distortFree() { if (dsMap >= 0) plat_rt_free(dsMap); if (dsTex >= 0) plat_fxtex_free(dsTex); if (dsHollow >= 0) plat_fxtex_free(dsHollow); dsHollow = -2; dsMap = dsTex = -2; dsFailed = false; }
static int dsSnap = -2; bool dsGpuOn = true;
void distortReleaseTargets() {
	distortFree();
	if (dsSnap >= 0) plat_rt_free(dsSnap);
	dsSnap = -2;
}
static bool dsSnapInit() { if (dsSnap == -2) { dsSnap = plat_rt_create(VIEW_W, LG_H); if (dsSnap < 0) { dsSnap = -1; game_log("distort: no snapshot target, CPU pass"); } } return dsSnap >= 0; }
static void dsSnapshot(int gp) { plat_rt_set(dsSnap); GlitchRun all = {0, 0, VIEW_W, LG_H, 0, 0, VIEW_W, LG_H}; plat_rt_copy_runs(gp, &all, 1); }
// Game rate < 1 (Distort.fx desaturation, k = 1 - rate): the Gameplay target := its own desaturated copy
static void dsDesat(int gp, float rate) { dsSnapshot(gp); plat_rt_set(gp); plat_rt_desat(dsSnap, 1.f - rate); }
// GPU pass for the screen-wide rect inputs (HeatWave haze, waterfalls, water, rumble columns, portal swirl, FakeWall): the same per-pixel arithmetic as dsCpuLoop (no anxiety), but the source texel of a
// pixel only changes where the map pixel does, so a row is cut into stretches of one map value and each stretch into copies from the snapshot (plat_rt_copy_runs): exact, no read-back. Rows whose copies
// continue the rows above (the source one row further down, or the same source row again) are merged into taller copies. false when the frame still needs more than 4000 (rumble columns) or there is no
// snapshot target.
static void dsPushRun(std::vector<GlitchRun> &runs, size_t row0, int sx, int sy, int sw, int dx, int y, int dw) { // sw == dw: a shifted stretch; sw == 1: one texel over dw pixels
	if (runs.size() > row0) { GlitchRun &p = runs.back();
		if (p.sy == sy && p.dx + p.dw == dx) {
			if (p.sw == p.dw && sw == dw && p.sx + p.sw == sx) { p.sw += sw; p.dw += dw; return; }
			if (p.sw == 1 && sw == 1 && p.sx == sx) { p.dw += dw; return; }
		}
	}
	runs.push_back({sx, sy, sw, 1, dx, y, dw, 1});
}
// The copies of the pixels x0 .. x1 - 1 of row y, which all read source row sy at the column of ((x + 0.5) / VIEW_W + a) + off (summed in this order, as the per-pixel pass does)
static void dsStretch(std::vector<GlitchRun> &runs, size_t row0, int x0, int x1, int y, int sy, float a, float off) {
	auto sx = [a, off](int x) { float u = ((float)x + 0.5f) / (float)VIEW_W + a + off; int q = (int)floorf(u * (float)VIEW_W); return q < 0 ? 0 : q >= VIEW_W ? VIEW_W - 1 : q; };
	const float t = 0.5f + (a + off) * (float)VIEW_W, f = t - floorf(t);
	if (f < 0.002f || f > 0.998f) { for (int x = x0; x < x1; x++) dsPushRun(runs, row0, sx(x), sy, 1, x, y, 1); return; } // near a texel edge the rounding decides pixel by pixel
	const int s = (int)floorf(t); // away from it: column x + s, clamped to the image
	const int lo = std::min(std::max(-s, x0), x1), hi = std::min(std::max(VIEW_W - s, lo), x1);
	if (lo > x0) dsPushRun(runs, row0, 0, sy, 1, x0, y, lo - x0);
	if (hi > lo) dsPushRun(runs, row0, lo + s, sy, hi - lo, lo, y, hi - lo);
	if (x1 > hi) dsPushRun(runs, row0, VIEW_W - 1, sy, 1, hi, y, x1 - hi);
}
// Merges the row just built (runs[row0 ..]) into the block above it (runs[blk .. row0)) when every copy continues it; blk becomes the start of the current block
static void dsMergeRow(std::vector<GlitchRun> &runs, size_t &blk, size_t row0) {
	const size_t n = runs.size() - row0;
	if (row0 > blk && row0 - blk == n) {
		bool down = true, same = true;
		for (size_t i = 0; i < n; i++) { const GlitchRun &a = runs[blk + i], &b = runs[row0 + i];
			if (a.sx != b.sx || a.sw != b.sw || a.dx != b.dx || a.dw != b.dw || a.dy + a.dh != b.dy) { down = same = false; break; }
			if (!(a.sh == a.dh && b.sy == a.sy + a.sh)) down = false;
			if (!(a.sh == 1 && b.sy == a.sy)) same = false;
		}
		if (down || same) { for (size_t i = 0; i < n; i++) { runs[blk + i].dh++; if (down) runs[blk + i].sh++; } runs.resize(row0); return; }
	}
	blk = row0;
}
static bool distortStripsBuild(std::vector<GlitchRun> &runs, const uint32_t *M, float camY, float waterSine, float waterAlpha, int step = 1) { // step 2 (Approximate): rows in pairs, both read one pair of source rows
	runs.clear(); size_t blk = 0;
	auto syf = [](float v) { int y = (int)floorf(v * 180.f) + LG_TOP; return y < 0 ? 0 : y >= LG_H ? LG_H - 1 : y; };
	for (int y = 0; y < LG_H; y += step) {
		const float uvy = ((float)(y - LG_TOP) + 0.5f * (float)step) / 180.f; const uint32_t *row = M + (size_t)(y + step / 2) * VIEW_W; const size_t row0 = runs.size();
		for (int x = 0; x < VIEW_W;) {
			const uint32_t m = row[x]; int e = x + 1; while (e < VIEW_W && row[e] == m) e++;
			float r = (float)(m >> 24) / 255.f, g = (float)((m >> 16) & 255) / 255.f, b = (float)((m >> 8) & 255) / 255.f, off = 0.f;
			if (b > 0.f) { float ang = (uvy * 180.f + camY) * 0.3f - b * waterSine; ang = ang * 0.159155f + 0.5f; ang -= floorf(ang); ang = ang * 6.28319f - 3.14159f; off = sinf(ang) * waterAlpha * 0.004f * ceilf(b); }
			const float cu = (r * 2.f - 1.f) * 0.044f, v1 = uvy + (g * 2.f - 1.f) * 0.078f;
			dsStretch(runs, row0, x, e, y / step, syf(v1) / step, cu, off); x = e;
		}
		dsMergeRow(runs, blk, row0);
		if (runs.size() > 4000) return false;
	}
	if (step > 1) for (GlitchRun &r : runs) { r.sy *= step; r.sh *= step; r.dy *= step; r.dh *= step; } // built and merged in row pairs
	return true;
}
static bool distortStrips(int gp, const uint32_t *M, float camY, float waterSine, float waterAlpha, int step = 1) {
	if (!dsSnapInit()) return false;
	static std::vector<GlitchRun> runs;
	if (!distortStripsBuild(runs, M, camY, waterSine, waterAlpha, step)) return false;
	dsSnapshot(gp);
	plat_rt_set(gp); plat_rt_copy_runs(dsSnap, runs.data(), (int)runs.size());
	return true;
}
typedef uint32_t (*DsPixel)(int px, int py); // the Displacement map at one pixel of the Gameplay target (premultiplied 0xRRGGBBAA)
static bool distortGpu(int gp, DsPixel map, float anx, int xa, int xb, int ya, int yb);
// ---- The Displacement map where no render hook draws rects: what DisplacementRenderer.BeforeRender leaves there - neutral (0.5, 0.5, 0), the eyeball's hollow circle, the bursts (util/displacementcircle,
// White * alpha, cut to their collider), then the FakeWall rects. The mesh pass reads it at four pixels per grid corner, so it is evaluated there on the CPU: no map target and no read-back. 8 bits after
// each draw, as in the target; bilinear like the GPU's filter (past the image's right / bottom edge lies the texture's empty padding), which may differ from the PICA's by a level.
struct DsStamp { const uint8_t *px; int stride, tw, th; float x, y, w, h; int sx, sy, sw, sh; float alpha; }; // straight RGBA image of tw x th (row length stride); texels (sx, sy, sw, sh) over the view rect (x, y, w, h)
static std::vector<DsStamp> dsStamps, dsWalls; // walls: only x, y, w, h
// Burst.Render: the circle's draw rect and texel rect, cut to the collider bounds grown by 1 + WorldClipPadding (integer truncation exactly as DisplacementRenderer.cs). false: nothing to draw.
static bool dsBurstStamp(const DisplacementBurst &b, float cx, float cy, const FxImg *ci, DsStamp &s) {
	float pc = fminf(fmaxf(b.percent, 0.f), 1.f), rad = b.scaleFrom + (b.scaleTo - b.scaleFrom) * pc, al = b.alphaFrom + (b.alphaTo - b.alphaFrom) * pc; // the port keeps the scales as radii
	if (rad <= 0.f || al <= 0.f || !ci) return false;
	s = {ci->px, ci->w, ci->w, ci->h, b.x - cx - rad, b.y - cy - rad, rad * 2.f, rad * 2.f, 0, 0, ci->w, ci->h, fminf(al, 1.f)};
	if (b.clipEnt < 0 || b.clipEnt >= (int)ents.size()) return true;
	const Ent &ce = ents[(size_t)b.clipEnt];
	float sc = rad / (float)(ci->w / 2), ox = (float)ci->w * 0.5f, oy = (float)ci->h * 0.5f; // scale = radius / (Width / 2); origin = texture centre
	int cxr = 0, cyr = 0, cw = ci->w, ch = ci->h;
	int vL = ce.x - (1 + b.clipPad), vT = ce.y - (1 + b.clipPad), vR = vL + ce.w + 1 + b.clipPad * 2, vB = vT + ce.h + 1 + b.clipPad * 2;
	float n3 = b.x - ox * sc; if (n3 < (float)vL) { int n4 = (int)(((float)vL - n3) / sc); ox -= (float)n4; cxr = n4; cw -= n4; }
	float n5 = b.y - oy * sc; if (n5 < (float)vT) { int n6 = (int)(((float)vT - n5) / sc); oy -= (float)n6; cyr = n6; ch -= n6; }
	float n7 = b.x + ((float)ci->w - ox) * sc; if (n7 > (float)vR) { int n8 = (int)((n7 - (float)vR) / sc); cw -= n8; }
	float n9 = b.y + ((float)ci->h - oy) * sc; if (n9 > (float)vB) { int n10 = (int)((n9 - (float)vB) / sc); ch -= n10; }
	if (cw <= 0 || ch <= 0) return false;
	s.x = b.x - ox * sc - cx; s.y = b.y - oy * sc - cy; s.w = (float)cw * sc; s.h = (float)ch * sc; s.sx = cxr; s.sy = cyr; s.sw = cw; s.sh = ch;
	return true;
}
static void dsStampsBuild(float cx, float cy, bool sw) {
	dsStamps.clear(); dsWalls.clear();
	if (sw) if (const FxImg *h = fxFind("util/displacementcirclehollow")) for (const Ent &e : ents) { // TempleBigEyeballShockwave: the hollow circle's left half (see dispHooksRender)
		if (e.removed || e.type != E_EYESHOCK || h->w < 2) continue;
		const int hw = h->w / 2; const float w = (float)hw * 0.9f, hh = (float)h->h * 1.5f, al = fminf(0.8f * e.pct, 1.f);
		if (al > 0.f) dsStamps.push_back({h->px, h->w, hw, h->h, e.fx - cx - w * 0.5f, e.fy - cy - hh * 0.5f, w, hh, 0, 0, hw, h->h, al});
	}
	const FxImg *ci = fxFind("util/displacementcircle");
	for (const DisplacementBurst &b : dispBursts) { DsStamp s; if (dsBurstStamp(b, cx, cy, ci, s)) dsStamps.push_back(s); }
	for (const Ent &e : ents) if (e.type == E_FAKEWALL && !e.removed) { DsStamp s = {}; s.x = (float)e.x - cx; s.y = (float)e.y - cy; s.w = (float)e.w; s.h = (float)e.h; dsWalls.push_back(s); }
}
static uint32_t dsMapPixel(int px, int py) {
	const float gx = (float)px + 0.5f, gy = (float)(py - LG_TOP) + 0.5f; // the pixel centre in view coordinates
	for (const DsStamp &w : dsWalls) if (gx >= w.x && gy >= w.y && gx < w.x + w.w && gy < w.y + w.h) return 0x808000FFu; // opaque, drawn last
	float c[3] = {128.f, 128.f, 0.f};
	for (const DsStamp &s : dsStamps) {
		if (gx < s.x || gy < s.y || gx >= s.x + s.w || gy >= s.y + s.h) continue;
		const float u = (float)s.sx + (gx - s.x) / s.w * (float)s.sw - 0.5f, v = (float)s.sy + (gy - s.y) / s.h * (float)s.sh - 0.5f;
		const int x0 = (int)floorf(u), y0 = (int)floorf(v); const float fx = u - (float)x0, fy = v - (float)y0;
		float t[4] = {0.f, 0.f, 0.f, 0.f};
		for (int k = 0; k < 4; k++) {
			const int xx = std::max(x0 + (k & 1), 0), yy = std::max(y0 + (k >> 1), 0); if (xx >= s.tw || yy >= s.th) continue;
			const uint8_t *q = s.px + ((size_t)yy * s.stride + xx) * 4; const float wg = ((k & 1) ? fx : 1.f - fx) * ((k >> 1) ? fy : 1.f - fy);
			for (int j = 0; j < 4; j++) t[j] += wg * (float)q[j];
		}
		const float a = t[3] * (1.f / 255.f) * s.alpha;
		for (int j = 0; j < 3; j++) c[j] = (float)(int)(t[j] * a + c[j] * (1.f - a) + 0.5f);
	}
	return ((uint32_t)c[0] << 24) | ((uint32_t)c[1] << 16) | ((uint32_t)c[2] << 8) | 0xFFu;
}
static bool dispRectHooksPresent() { // the render hooks that draw rects (the strips pass); the eyeball's circle goes through the mesh
	for (const Ent &e : ents) if (!e.removed && (e.type == E_WATERFALL || e.type == E_BIGWATERFALL || e.type == E_WATER || e.type == E_RUMBLETRIG)) return true;
	return mpSwirlOn;
}
static void dsCpuLoop(const uint32_t *G, const uint32_t *M, uint32_t *O, float anx, float rate, float camY, float waterSine, float waterAlpha, int xa, int xb, int ya, int yb);
extern bool dsGpuOn;
void distortApply(int gp, float cx, float cy) { // the Gameplay target `gp` is distorted in place (Distort.Render)
	dsIdle = 0;
	const bool sw = fxPassOn(FXP_DISTORT); // the screen-wide inputs need the switch, the bursts do not
	const float anx = sw ? distortAnxiety : 0.f, rate = sw ? distortGameRate : 1.f, camY = floorf(cy), waterSine = dsTimer * 16.f * distortWaterSineDir, waterAlpha = sw ? distortWaterAlpha : 0.f;
	const bool heat = sw && heatWaveDisplacing();
	// GPU: the rect inputs (HeatWave haze, waterfalls, water, rumble columns, portal swirl, FakeWall) as runs of copies, then the smooth ones (bursts, the eyeball's circle, anxiety) as a mesh gather, then the
	// game-rate desaturation. Deviation: with both kinds at once the original distorts through ONE blended map; two passes in a row differ by at most the rect inputs' own offset (about 2 px) inside a circle.
	if (dsGpuOn) {
		const bool rects = heat || (sw && dispRectHooksPresent());
		bool rectsDone = !rects;
		if (rects) { // the map is composed on the CPU, the gather is runs of copies on the GPU
			static std::vector<uint32_t> Mh; Mh.assign((size_t)VIEW_W * LG_H, heat ? 0x80801AFFu : 0x808000FFu);
			dsCpuMapOut = Mh.data(); dispHooksRender(cx, cy);
			for (const Ent &e : ents) if (e.type == E_FAKEWALL && !e.removed) dsRectOut((float)e.x - cx, (float)e.y - cy, (float)e.w, (float)e.h, 0x808000FFu);
			dsCpuMapOut = nullptr;
			rectsDone = distortStrips(gp, Mh.data(), camY, waterSine, waterAlpha, fxPassApprox(FXP_DISTORT) ? 2 : 1);
		}
		if (rectsDone || !plat_rt_read_current()) { // a refused strips frame without a read-back: the rect inputs are left out, the rest still runs
			dsStampsBuild(cx, cy, sw);
			bool ok = true;
			if (anx > 0.f || !dsStamps.empty()) {
				int xa = 0, xb = VIEW_W, ya = 0, yb = LG_H;
				if (anx <= 0.f) { // outside every circle the map is neutral: only their bounding box can change
					int bx0 = VIEW_W, bx1 = 0, by0 = LG_H, by1 = 0;
					for (const DsStamp &m : dsStamps) { bx0 = std::min(bx0, (int)floorf(m.x) - 2); bx1 = std::max(bx1, (int)ceilf(m.x + m.w) + 2); by0 = std::min(by0, (int)floorf(m.y) + LG_TOP - 2); by1 = std::max(by1, (int)ceilf(m.y + m.h) + LG_TOP + 2); }
					xa = std::max(0, bx0); xb = std::min(VIEW_W, bx1); ya = std::max(0, by0); yb = std::min(LG_H, by1);
				}
				ok = distortGpu(gp, dsStamps.empty() ? nullptr : dsMapPixel, anx, xa, xb, ya, yb);
			}
			if (ok || rects || !plat_rt_read_current()) { if (rate < 1.f) dsDesat(gp, rate); return; }
		}
	}
	// CPU pass (the passes above unavailable): it needs this frame's pixels
	if (!plat_rt_read_current()) return;
	if (dsMap == -2) {
		dsMap = plat_rt_create(VIEW_W, LG_H); const FxImg *c = fxFind("util/displacementcircle"); if (c) dsTex = plat_fxtex_create(c->w, c->h, c->px);
		if (dsMap < 0 || dsTex < 0) { distortFree(); dsFailed = true; game_log("distort: no render target / texture"); return; }
		plat_rt_origin(dsMap, 0.f, (float)LG_TOP);
	}
	// DisplacementRenderer.BeforeRender: Clear((0.5, 0.5, 0, 1)), then every Burst: Texture.Draw(position, centre, White * alpha, scale)
	plat_rt_base(-1); plat_rt_set(dsMap); plat_rt_clear(sw && heatWaveDisplacing() ? 0x80801AFFu : 0x808000FFu); // Clear((0.5, 0.5, 0, 1)); HeatWave.RenderDisplacement: Draw.Rect(Camera - 5, 370 x 190, (0.5, 0.5, 0.1, 1)) = 26/255 blue
	if (sw) dispHooksRender(cx, cy); // HeatWave.RenderDisplacement (the clear above), then the DisplacementRenderHook components
	for (const DisplacementBurst &b : dispBursts) { DsStamp m; if (dsBurstStamp(b, cx, cy, fxFind("util/displacementcircle"), m)) plat_fxtex_draw_sub(dsTex, m.x, m.y, m.w, m.h, m.alpha, m.sx, m.sy, m.sw, m.sh); }
	for (const Ent &e : ents) if (e.type == E_FAKEWALL && !e.removed) rect((float)e.x - cx, (float)e.y - cy, (float)e.w, (float)e.h, 0x808000FFu); // FakeWall: Draw.Rect(.., (0.5, 0.5, 0, 1)) after the bursts
	size_t n = (size_t)VIEW_W * LG_H;
	// Outside every burst the map is the neutral (0.5, 0.5, 0): u1 = u, v1 = v, i.e. the pixel itself. Without the screen-wide inputs only the bounding box of the bursts can change, so the rest is copied.
	int xa = 0, xb = VIEW_W, ya = 0, yb = LG_H;
	const bool screenWide = sw && (anx > 0.f || rate < 1.f || heatWaveDisplacing() || dispHooksPresent());
	if (!screenWide) {
		int bx0 = VIEW_W, bx1 = 0, by0 = LG_H, by1 = 0;
		for (const DisplacementBurst &b : dispBursts) {
			float pc = fminf(fmaxf(b.percent, 0.f), 1.f), rad = b.scaleFrom + (b.scaleTo - b.scaleFrom) * pc;
			if (rad <= 0.f) continue;
			float l = b.x - cx - rad, t = b.y - cy - rad, r = b.x - cx + rad, bt = b.y - cy + rad;
			bx0 = std::min(bx0, (int)floorf(l) - 2); bx1 = std::max(bx1, (int)ceilf(r) + 2); by0 = std::min(by0, (int)floorf(t) + LG_TOP - 2); by1 = std::max(by1, (int)ceilf(bt) + LG_TOP + 2);
		}
		xa = std::max(0, bx0); xb = std::min(VIEW_W, bx1); ya = std::max(0, by0); yb = std::min(LG_H, by1);
	}
	static std::vector<uint32_t> G, M, O; G.resize(n); M.resize(n); O.resize(n);
	if (!plat_rt_read(gp, G.data()) || !plat_rt_read(dsMap, M.data())) return;
	if (!screenWide) memcpy(O.data(), G.data(), n * sizeof(uint32_t));
	dsCpuLoop(G.data(), M.data(), O.data(), anx, rate, camY, waterSine, waterAlpha, xa, xb, ya, yb);
	plat_rt_write(gp, O.data());
}
// CPU pass: the per-pixel Distort.fx (Displace / Distort technique) over the rows ya .. yb - 1, columns xa .. xb - 1 of O
static void dsCpuLoop(const uint32_t *G, const uint32_t *M, uint32_t *O, float anx, float rate, float camY, float waterSine, float waterAlpha, int xa, int xb, int ya, int yb) {
	const float k = 1.f - rate; const bool dist = anx > 0.f || rate < 1.f;
	auto sx = [](float u) { int x = (int)floorf(u * (float)VIEW_W); return x < 0 ? 0 : x >= VIEW_W ? VIEW_W - 1 : x; };
	auto sy = [](float v) { int y = (int)floorf(v * 180.f) + LG_TOP; return y < 0 ? 0 : y >= LG_H ? LG_H - 1 : y; };
	for (int y = ya; y < yb; y++) {
		float uvy = ((float)(y - LG_TOP) + 0.5f) / 180.f;
		for (int x = xa; x < xb; x++) {
			uint32_t m = M[(size_t)y * VIEW_W + x]; float r = (float)(m >> 24) / 255.f, g = (float)((m >> 16) & 255) / 255.f, b = (float)((m >> 8) & 255) / 255.f;
			float uvx = ((float)x + 0.5f) / (float)VIEW_W, off = 0.f;
			if (b > 0.f) { float ang = (uvy * 180.f + camY) * 0.3f - b * waterSine; ang = ang * 0.159155f + 0.5f; ang -= floorf(ang); ang = ang * 6.28319f - 3.14159f; off = sinf(ang) * waterAlpha * 0.004f * ceilf(b); }
			float u1 = uvx + (r * 2.f - 1.f) * 0.044f + off, v1 = uvy + (g * 2.f - 1.f) * 0.078f;
			uint32_t out;
			if (!dist) out = G[(size_t)sy(v1) * VIEW_W + sx(u1)];
			else {
				float px = u1 - distortAnxietyOriginX, py = v1 - distortAnxietyOriginY, d = sqrtf(px * px + py * py) * anx * 0.04f;
				uint32_t C = G[(size_t)sy(v1) * VIEW_W + sx(u1)], L = G[(size_t)sy(v1) * VIEW_W + sx(u1 - d)], Rr = G[(size_t)sy(v1) * VIEW_W + sx(u1 + d)];
				float cr = (float)(Rr >> 24), cg = (float)((C >> 16) & 255), cb = (float)((L >> 8) & 255), gray = 0.59f * cg + 0.3f * cr + 0.11f * cb;
				cr += k * (gray - cr); cg += k * (gray - cg); cb += k * (gray - cb);
				auto cl = [](float v) { return (uint32_t)(v < 0.f ? 0.f : v > 255.f ? 255.f : v + 0.5f); };
				out = (cl(cr) << 24) | (cl(cg) << 16) | (cl(cb) << 8) | (L & 255u);
			}
			O[(size_t)y * VIEW_W + x] = out;
		}
	}
}
// GPU pass (default; dsGpuOn): the gather as a mesh. A copy of the Gameplay target is the source; over the box (xa .. xb, ya .. yb) a grid of cells whose corners carry the source position
// (corner + the map's offset, and +/- the anxiety split) is drawn into the Gameplay target with nearest sampling, replacing it: the GPU interpolates the position linearly inside a cell, the CPU
// pass evaluates it per pixel. The map is evaluated on the CPU at the grid corners (dsMapPixel: the mean of the four pixels around a corner, no Displacement target); the bursts' offsets are smooth,
// so a 2 .. 4 px cell is within a fraction of a pixel of the per-pixel result, but a sharp edge in the map (the clipped rim of a Burst.WorldClipCollider) is smeared over one cell. Anxiety is
// analytic (no map needed): three passes, one per colour channel, taps u + d (R), u (G), u - d (B and alpha), cells 10 px. Water / HeatWave / rect hooks go through distortStrips first (a
// sine per pixel, sharp rects) and game rate < 1 through dsDesat afterwards.
static bool distortGpu(int gp, DsPixel M, float anx, int xa, int xb, int ya, int yb) {
	if (xb <= xa || yb <= ya) return true;
	if (!M && anx <= 0.f) return true; // neutral map: the picture is unchanged (game rate < 1 desaturates it afterwards)
	if (!dsSnapInit()) return false;
	const int cellCap = !M && fxPassApprox(FXP_DISTORT) ? 160 : 700; int step = 2; // Approximate: the anxiety split alone is smooth, cells about twice as wide (bursts keep theirs)
	for (;; step++) { int cols = (xb - xa + step - 1) / step, rows = (yb - ya + step - 1) / step; if (cols * rows <= cellCap || step >= 40) break; }
	int cols = (xb - xa + step - 1) / step, rows = (yb - ya + step - 1) / step;
	struct Vx { float x, y, tx, ty, d; }; static std::vector<Vx> grid; grid.resize((size_t)(cols + 1) * (rows + 1));
	const float W = (float)VIEW_W, Wmax = W - 0.001f, Hmax = (float)LG_H - 0.001f;
	auto mapAt = [&](int x, int y, float &r, float &g) { // the mean of the four pixels around the corner (x, y), neutral without a map
		if (!M) { r = g = 0.5f; return; }
		float sr = 0.f, sg = 0.f;
		for (int dy = -1; dy <= 0; dy++) for (int dx = -1; dx <= 0; dx++) { int px = std::min(std::max(x + dx, 0), VIEW_W - 1), py = std::min(std::max(y + dy, 0), LG_H - 1); uint32_t m = M(px, py); sr += (float)(m >> 24); sg += (float)((m >> 16) & 255u); }
		r = sr / (4.f * 255.f); g = sg / (4.f * 255.f);
	};
	for (int j = 0; j <= rows; j++) for (int i = 0; i <= cols; i++) {
		int x = std::min(xa + i * step, xb), y = std::min(ya + j * step, yb); float r, g; mapAt(x, y, r, g);
		float offU = (r * 2.f - 1.f) * 0.044f, offV = (g * 2.f - 1.f) * 0.078f;
		float u1 = (float)x / W + offU, v1 = (float)(y - LG_TOP) / 180.f + offV;
		float px = u1 - distortAnxietyOriginX, py = v1 - distortAnxietyOriginY, d = anx > 0.f ? sqrtf(px * px + py * py) * anx * 0.04f * W : 0.f;
		grid[(size_t)j * (cols + 1) + i] = {(float)x, (float)(y - LG_TOP), u1 * W, v1 * 180.f + (float)LG_TOP, d};
	}
	dsSnapshot(gp); // the source
	plat_rt_set(gp);
	static std::vector<PVtx> vt; vt.clear();
	const int nPass = anx > 0.f ? 3 : 1; const int masks[3] = {anx > 0.f ? 1 : 15, 2, 4 | 8}; const float shift[3] = {1.f, 0.f, -1.f};
	for (int pass = 0; pass < nPass; pass++) {
		vt.clear();
		auto V = [&](const Vx &q) { PVtx p; p.x = q.x; p.y = q.y; p.u = std::min(std::max(q.tx + shift[anx > 0.f ? pass : 1] * q.d, 0.f), Wmax); p.v = std::min(std::max(q.ty, 0.f), Hmax); p.r = p.g = p.b = p.a = 1.f; vt.push_back(p); };
		for (int j = 0; j < rows; j++) for (int i = 0; i < cols; i++) {
			const Vx &a = grid[(size_t)j * (cols + 1) + i], &b = grid[(size_t)j * (cols + 1) + i + 1], &c = grid[(size_t)(j + 1) * (cols + 1) + i], &d2 = grid[(size_t)(j + 1) * (cols + 1) + i + 1];
			V(a); V(b); V(c); V(b); V(d2); V(c);
		}
		plat_rt_tris_replace(dsSnap, vt.data(), (int)vt.size(), masks[pass]);
	}
	return true;
}

// host dev (DSSELF=1): a smooth radial map (two bursts) and an anxiety split over a random Gameplay target, the GPU mesh against the per-pixel CPU pass
static const uint32_t *dsTestMap; static uint32_t dsTestPixel(int x, int y) { return dsTestMap[(size_t)y * VIEW_W + x]; }
void distortSelfTest() {
	int gp = plat_rt_create(VIEW_W, LG_H); if (gp < 0) { printf("distort selftest: no target\n"); return; }
	plat_rt_origin(gp, 0.f, (float)LG_TOP);
	uint32_t s = 31337u; auto rnd = [&]() { s = s * 1664525u + 1013904223u; return s >> 8; };
	plat_rt_set(gp); plat_rt_clear(0x00000000u);
	for (int i = 0; i < 400; i++) rect((float)(int)(rnd() % 320), (float)(int)(rnd() % 190) - 6.f, (float)(2 + rnd() % 30), (float)(2 + rnd() % 20), (rnd() << 8) | 0xFFu);
	plat_rt_set(-1);
	size_t n = (size_t)VIEW_W * LG_H; std::vector<uint32_t> G(n), M(n), A(n), B(n), snap(n); plat_rt_read(gp, G.data()); snap = G;
	for (size_t i = 0; i < n; i++) { int x = (int)(i % VIEW_W), y = (int)(i / VIEW_W); float best = 0.f, ox = 0.f, oy = 0.f;
		const float cs[2][3] = {{120.f, 100.f, 40.f}, {230.f, 80.f, 28.f}};
		for (auto &c : cs) { float dx = (float)x - c[0], dy = (float)y - c[1], r = sqrtf(dx * dx + dy * dy); if (r < c[2] && r > 0.f) { float w = sinf(r / c[2] * 3.14159f) * 0.8f; if (w > best) { best = w; ox = dx / r * w; oy = dy / r * w; } } }
		auto q = [](float v) { return (uint32_t)(fminf(fmaxf(v, 0.f), 1.f) * 255.f + 0.5f); };
		M[i] = (q(0.5f + ox * 0.5f) << 24) | (q(0.5f + oy * 0.5f) << 16) | 0x000000FFu; }
	distortAnxietyOriginX = 0.45f; distortAnxietyOriginY = 0.55f;
	struct Case { const char *name; float anx; bool useMap; } cases[3] = {{"bursts only", 0.f, true}, {"anxiety 0.6 only", 0.6f, false}, {"bursts + anxiety 1.0", 1.f, true}};
	for (const Case &cs : cases) {
		int xa = 0, xb = VIEW_W, ya = 0, yb = LG_H; if (cs.anx <= 0.f) { xa = 70; xb = 290; ya = 30 + LG_TOP; yb = 160 + LG_TOP; }
		std::vector<uint32_t> Mm = cs.useMap ? M : std::vector<uint32_t>(n, 0x808000FFu);
		A = G; dsCpuLoop(G.data(), Mm.data(), A.data(), cs.anx, 1.f, 0.f, 0.f, 0.f, xa, xb, ya, yb);
		plat_rt_write(gp, snap.data());
		dsTestMap = M.data(); if (!distortGpu(gp, cs.useMap ? dsTestPixel : (DsPixel)nullptr, cs.anx, xa, xb, ya, yb)) { printf("distort selftest: GPU pass refused\n"); return; }
		plat_rt_read(gp, B.data()); plat_rt_write(gp, snap.data());
		long dif = 0, big = 0, region = 0; int mx = 0;
		for (int y = ya; y < yb; y++) for (int x = xa; x < xb; x++) { size_t i = (size_t)y * VIEW_W + x; region++; int d = 0; for (int sh = 0; sh < 32; sh += 8) d = std::max(d, abs((int)((A[i] >> sh) & 255u) - (int)((B[i] >> sh) & 255u))); if (d) dif++; if (d > 32) big++; mx = std::max(mx, d); }
		printf("distort selftest (%s): region %ld px | differing %ld (%.2f %%) | >32: %ld (%.2f %%) | max diff %d\n", cs.name, region, dif, 100.0 * dif / region, big, 100.0 * big / region, mx);
	}
	// analytic burst map (dsMapPixel) against the map drawn into a target by the draw calls
	if (const FxImg *ci = fxFind("util/displacementcircle")) {
		int mapRt = plat_rt_create(VIEW_W, LG_H), tex = plat_fxtex_create(ci->w, ci->h, ci->px);
		if (mapRt >= 0 && tex >= 0) {
			plat_rt_origin(mapRt, 0.f, (float)LG_TOP);
			std::vector<DisplacementBurst> keep = dispBursts; dispBursts.clear();
			const float bs[4][4] = {{100.f, 80.f, 40.f, 1.f}, {118.f, 96.f, 23.5f, 0.6f}, {250.3f, 40.7f, 57.f, 0.35f}, {20.f, 175.f, 31.f, 0.8f}};
			for (auto &q : bs) { DisplacementBurst b{}; b.x = q[0]; b.y = q[1]; b.scaleFrom = b.scaleTo = q[2]; b.alphaFrom = b.alphaTo = q[3]; b.clipEnt = -1; dispBursts.push_back(b); }
			dsStampsBuild(0.f, 0.f, false); dsWalls.clear();
			plat_rt_set(mapRt); plat_rt_clear(0x808000FFu);
			for (const DsStamp &m : dsStamps) plat_fxtex_draw_sub(tex, m.x, m.y, m.w, m.h, m.alpha, m.sx, m.sy, m.sw, m.sh);
			plat_rt_set(-1); std::vector<uint32_t> R(n); plat_rt_read(mapRt, R.data());
			long dif = 0, big = 0, in = 0; int mx = 0;
			for (int y = 0; y < LG_H; y++) for (int x = 0; x < VIEW_W; x++) { uint32_t a = R[(size_t)y * VIEW_W + x], q = dsMapPixel(x, y); if ((a >> 8) != 0x808000u) in++; int d = 0; for (int sh = 8; sh < 32; sh += 8) d = std::max(d, abs((int)((a >> sh) & 255u) - (int)((q >> sh) & 255u))); if (d) dif++; if (d > 2) big++; mx = std::max(mx, d); }
			if (!in) printf("distort selftest (analytic burst map): skipped, this build draws no sub-textures into the reference map\n"); else
			printf("distort selftest (analytic burst map): %ld px inside circles | differing %ld | >2: %ld | max channel diff %d\n", in, dif, big, mx);
			dispBursts = keep;
		}
		if (mapRt >= 0) plat_rt_free(mapRt);
		if (tex >= 0) plat_fxtex_free(tex);
	}
	// rect map with water: the strips pass against the per-pixel loop (no anxiety): must be identical
	{
		std::vector<uint32_t> Mr(n, 0x808000FFu); uint32_t s2 = 555u; auto r2 = [&]() { s2 = s2 * 1664525u + 1013904223u; return s2 >> 8; };
		auto q = [](float v) { return (uint32_t)(fminf(fmaxf(v, 0.f), 1.f) * 255.f + 0.5f); };
		for (int i = 0; i < 12; i++) { int x0 = r2() % 300, y0 = r2() % 170, w = 8 + r2() % 40, h = 10 + r2() % 90; uint32_t col = (q(0.5f) << 24) | (q(0.5f + ((int)(r2() % 9) - 4) * 0.01f) << 16) | (q((r2() % 3) * 0.4f) << 8) | 0xFFu; for (int y = y0; y < std::min(LG_H, y0 + h); y++) for (int x = x0; x < std::min(VIEW_W, x0 + w); x++) Mr[(size_t)y * VIEW_W + x] = col; }
		A = G; dsCpuLoop(G.data(), Mr.data(), A.data(), 0.f, 1.f, 37.f, 1.7f, 0.6f, 0, VIEW_W, 0, LG_H);
		plat_rt_write(gp, snap.data()); bool ok = distortStrips(gp, Mr.data(), 37.f, 1.7f, 0.6f); plat_rt_read(gp, B.data()); plat_rt_write(gp, snap.data());
		long dif = 0; for (size_t i = 0; i < n; i++) if (A[i] != B[i]) dif++;
		printf("distort selftest (rect map with water, strips): %s | differing %ld of %zu px\n", ok ? "ran" : "REFUSED", dif, n);
	}
	// game rate 0.6 desaturation: the TEV chain against the CPU formula
	{
		std::vector<uint32_t> Mn(n, 0x808000FFu); A = G; dsCpuLoop(G.data(), Mn.data(), A.data(), 0.f, 0.6f, 0.f, 0.f, 0.f, 0, VIEW_W, 0, LG_H);
		plat_rt_write(gp, snap.data()); if (!dsSnapInit()) return; dsDesat(gp, 0.6f); plat_rt_read(gp, B.data()); plat_rt_write(gp, snap.data());
		long dif = 0, big = 0; int mx = 0; double sum = 0;
		for (size_t i = 0; i < n; i++) { int d = 0; for (int sh = 8; sh < 32; sh += 8) d = std::max(d, abs((int)((A[i] >> sh) & 255u) - (int)((B[i] >> sh) & 255u))); if (d) dif++; if (d > 2) big++; mx = std::max(mx, d); sum += d; }
		printf("distort selftest (game rate 0.6 desaturation): differing %ld | >2: %ld | max channel diff %d | mean %.3f\n", dif, big, mx, sum / (double)n);
	}
}
