// bloom.cpp - the Level buffer, BloomRenderer.Apply (COSMETIC, FXP_BLOOM) and ColorGrade (COSMETIC, FXP_GRADE). Celeste 1.4.0.0.
//
// Level buffer (GameplayBuffers.Level, 320x180): Background + the Gameplay buffer + Foreground; Bloom.Apply runs on it before the Foreground, ColorGrade is the effect of the
// final draw of it to the screen. Port: a 320x194 target (6 rows above, 8 below for the screen-fit Backdrop rows) that the whole world is drawn into while a pass needs it;
// it is drawn over the screen (with the view zoom) at the end.
//
// BloomRenderer.Apply: GaussianBlur.Blur(Level, TempA, TempB) (GaussianBlur9: horizontal then vertical, weights 0.18 0.15 0.12 0.09 0.05, taps 0..4 texels, decoded from
// Effects/GaussianBlur.xnb) -> TempA is cleared and receives the mask: BloomPoint gradients (util/bloomgradient, scaled to Radius * 2, White * Alpha), `Draw.Rect(-10, -10, 340, 200,
// White * Base)` -> the blurred RGB replaces TempA's RGB, the mask alpha is kept (BlurredScreenToMask) -> Level.rgb += TempA.rgb * TempA.a once per unit of Bloom.Strength (AdditiveMaskToScreen).
// Same targets and blends as the original (plat_rt_blur / plat_rt_blit). NOT ported: the other CustomBloom users (PlaybackBillboard and SeekerBarrierRenderer are wired); the BloomPoints of a few
// entities (decal mosaic_b, satellite, summit gems, reflection statue, star-fly; entities add theirs with bloomAdd()); clamp-to-edge taps at the target border.
//
// ColorGrade (Effects/ColorGrade.xnb, decoded): out = LUT3D(colour) with the LUT a 256x16 strip of 16 slices of 16x16: x = slice * 16 + r, y = g; the lookup is
//   r: texel x = R * 15 (exact lattice), g: texel y = G * 16 and slice = B * 16 (the shader scales G and B by 16, not 15: replicated as decoded; indices clamp to 15), bilinear in the slice,
//   lerp between slice A = min(floor(B * 16), 15) and slice min(A + 1, 15) by frac(B * 16); two grades blend by `percent` (Level.colorGradeEase). Level.NextColorGrade / SnapColorGrade
//   keep the original state machine (fxlevel.cpp). A dependent texture read has no 3DS GPU equivalent, so this runs on the CPU over a read-back of the Level target (plat_rt_read /
//   plat_rt_write): ~57 k pixels, a direct-mapped colour cache makes the pixel-art frames cheap; the cost is documented in EFFECTS.md (estimate, not measured).
#include "game_internal.h"

static int blLevel = -2, blA = -2, blB = -2, blDiv = 0, blIdle = 0, blGrad = -2; static bool blFailed = false;
// ---- fx.bin (tools/fx_assets.py): grading LUTs + util/bloomgradient + util/displacementcircle
std::vector<uint8_t> fxBlob; static std::vector<FxImg> fxImgs; static bool fxLoaded = false;
static void fxDataLoad() {
	if (fxLoaded) return;
	fxLoaded = true;
	size_t n = 0; uint8_t *d = plat_load("fx.bin", &n);
	if (!d) return;
	fxBlob.assign(d, d + n); free(d);
	if (n < 8 || memcmp(fxBlob.data(), "CFXA", 4)) { fxBlob.clear(); return; }
	uint32_t cnt; memcpy(&cnt, fxBlob.data() + 4, 4); size_t p = 8;
	for (uint32_t i = 0; i < cnt && p < n; i++) {
		FxImg im; unsigned l = fxBlob[p]; if (p + 1 + l + 5 > n) break;
		im.name.assign((const char *)&fxBlob[p + 1], l); p += 1 + l;
		im.kind = fxBlob[p]; im.w = fxBlob[p + 1] | (fxBlob[p + 2] << 8); im.h = fxBlob[p + 3] | (fxBlob[p + 4] << 8); p += 5;
		size_t sz = (size_t)im.w * im.h * 4; if (p + sz > n) break;
		im.px = &fxBlob[p]; p += sz; fxImgs.push_back(im);
	}
}
const FxImg *fxFind(const std::string &name) { fxDataLoad(); for (const FxImg &i : fxImgs) if (i.name == name) return &i; return nullptr; }

// ---- BloomPoints of this frame (entities add theirs while they draw)
std::vector<BloomPt> blPoints; static size_t blSeen = 0, blAppliedN = 0; // blSeen: the points of the last frame (decides whether the Level target is needed before they are drawn)
void bloomAdd(float x, float y, float alpha, float radius) { if (mrSuppress) return; blPoints.push_back({x, y, alpha, radius}); }
std::vector<BloomRc> blRects; // CustomBloom.OnRenderBloom rectangles of this frame (PlaybackBillboard: Draw.Rect(Collider, White * 0.4))
void bloomAddRect(float x, float y, float w, float h, float alpha) { if (mrSuppress) return; blRects.push_back({x, y, w, h, alpha}); }
static std::vector<float> blWhite, blWhiteScr; // x, y, w, h each (world), and the same relative to the camera
void bloomAddWhite(float x, float y, float w, float h) { if (mrSuppress || !fxPassOn(FXP_BLOOM)) return; blWhite.insert(blWhite.end(), {x, y, w, h}); }

// ---- which passes need the Level target
static bool bloomWanted() { return fxPassOn(FXP_BLOOM) && lvBloomStrength > 0.f && (lvBloomBase > 0.f || blSeen > 0); }
static bool gradeActive(std::string *fromN = nullptr, std::string *toN = nullptr) { // the effective grades of this frame (Level.Render)
	std::string to = sessColorGrade.empty() ? "none" : sessColorGrade, from = cgLast.empty() ? "none" : cgLast;
	bool blend = cgEase > 0.f && from != to;
	if (fromN) *fromN = blend ? from : to; if (toN) *toN = to;
	return blend || to != "none";
}
static bool gradeRunnable(); // this frame's grade has a pass that works here (below)
static bool gradeWanted() { return fxPassOn(FXP_GRADE) && !fxPassApprox(FXP_GRADE) && gradeActive() && fxFind(sessColorGrade.empty() ? "none" : sessColorGrade) != nullptr && gradeRunnable(); }
static bool glitchWanted() { return glitchValue > 0.f && !settings.DisableFlashes && fxPassOn(FXP_DISTORT); } // Glitch.Apply: Value > 0 && !DisableFlashes (the port gates the CPU pass with the Distort effects switch)
static bool approxGreyWanted();
static bool levelWanted() { return bloomWanted() || gradeWanted() || approxGreyWanted() || glitchWanted() || assists().MirrorMode; } // MirrorMode: the original always renders into GameplayBuffers.Level and flips it at the final blit

static int blGradeTmp = -2, blGlitchTmp = -2;
static void bloomFree() {
	if (blLevel >= 0) plat_rt_free(blLevel); if (blA >= 0) plat_rt_free(blA); if (blB >= 0) plat_rt_free(blB); if (blGrad >= 0) plat_fxtex_free(blGrad);
	blLevel = blA = blB = blGrad = -2; blDiv = 0; blFailed = false;
}
// Options > Effects changed (menu update, outside the GPU frame: the video memory is free again at once). The Level / lighting targets are made anew by the next Level.Render, and an
// allocation that failed with the previous settings is tried again.
void effectsTargetsReset() {
	bloomFree(); fxBaseRt = -1; lightingFree();
	if (blGradeTmp >= 0) plat_rt_free(blGradeTmp);
	if (blGlitchTmp >= 0) plat_rt_free(blGlitchTmp);
	blGradeTmp = blGlitchTmp = -2;
}
// Bloom, Approximate mode (port option, EFFECTS.md "Bloom, Approximate mode"): half-resolution working targets whatever the Light buffer setting says, the Level reduced 2:1 once,
// then three linear taps a direction (the nine-tap Gaussian's spread at half size) instead of nine; mask, BlurredScreenToMask and AdditiveMaskToScreen are the Original's.
static int bloomDivisor() { return (stereoRequested || fxPassApprox(FXP_BLOOM)) ? 2 : fxDivisor(); }
// start of Level.Render: true = the whole world below goes into the Level target (call levelEnd after the Foreground)
bool bloomBegin() {
	blSeen = blPoints.size() + blRects.size() + blWhite.size() + blAppliedN; blAppliedN = 0; blPoints.clear(); blRects.clear(); blWhite.clear();
	if (!levelWanted()) { blPoints.clear(); blRects.clear(); if (blLevel != -2 && ++blIdle > 120) bloomFree(); fxBaseRt = -1; return false; }
	blIdle = 0;
	if (blLevel >= 0 && blDiv != bloomDivisor()) { bloomFree(); blPoints.clear(); blRects.clear(); blWhite.clear(); fxBaseRt = -1; return false; } // as lightingBegin: new targets next frame
	if (blLevel == -2 && !blFailed) {
		blDiv = bloomDivisor();
		blLevel = plat_rt_create(VIEW_W, LG_H); blA = plat_rt_create(VIEW_W / blDiv, (LG_H + blDiv - 1) / blDiv); blB = plat_rt_create(VIEW_W / blDiv, (LG_H + blDiv - 1) / blDiv);
		if (const FxImg *g = fxFind("util/bloomgradient")) blGrad = plat_fxtex_create(g->w, g->h, g->px);
		if (blLevel < 0 || blA < 0 || blB < 0) { bloomFree(); blFailed = true; game_log("effects: no render target (out of VRAM)"); }
		else plat_rt_origin(blLevel, 0.f, (float)LG_TOP), plat_rt_origin(blA, 0.f, (float)LG_TOP), plat_rt_origin(blB, 0.f, (float)LG_TOP);
	}
	if (blLevel < 0) { blPoints.clear(); blRects.clear(); blWhite.clear(); fxBaseRt = -1; return false; }
	fxBaseRt = blLevel; plat_rt_base(blLevel); plat_rt_set(-1); plat_rt_clear(0x00000000);
	return true;
}
// Bloom.Apply(Level): after the Gameplay buffer was drawn over the Background, before the Foreground
void bloomApply(float cx, float cy) {
	float strength = lvBloomStrength; if (!(strength > 0.f) || !fxPassOn(FXP_BLOOM)) { blAppliedN = blPoints.size() + blRects.size() + blWhite.size(); blPoints.clear(); blRects.clear(); blWhite.clear(); return; }
	plat_rt_base(-1); // the targets below are set explicitly; the Level target is the destination of the last step
	if ((stereoRequested || fxPassApprox(FXP_BLOOM)) && blDiv == 2) {
		static const float one = 1.f, zero = 0.f, off[3] = {-1.1667f, 0.f, 1.1667f}, w[3] = {0.298f, 0.404f, 0.298f}; // 76 + 103 + 76 = 255
		plat_rt_set(blB); plat_rt_clear(0x00000000); plat_rt_blur_taps(blLevel, true, 1, &zero, &one); // Level -> TempB at half size: the linear filter averages each 2 x 2 block
		plat_rt_set(blA); plat_rt_clear(0x00000000); plat_rt_blur_taps(blB, true, 3, off, w);
		plat_rt_set(blB); plat_rt_clear(0x00000000); plat_rt_blur_taps(blA, false, 3, off, w);
	} else {
		plat_rt_set(blA); plat_rt_clear(0x00000000); plat_rt_blur(blLevel, true, 1.f);   // GaussianBlur.Blur: Level -> TempA (horizontal)
		plat_rt_set(blB); plat_rt_clear(0x00000000); plat_rt_blur(blA, false, 1.f);      // TempA -> TempB (vertical)
	}
	plat_rt_set(blA); plat_rt_clear(0x00000000);                                     // the mask target
	if (lvBloomBase < 1.f && blGrad >= 0)
		for (const BloomPt &b : blPoints) { // gradient.DrawCentered(Position, White * Alpha, Radius * 2 / gradient.Width)
			if (b.radius <= 0.f || b.alpha <= 0.f) continue;
			plat_fxtex_draw(blGrad, b.x - cx - b.radius, b.y - cy - b.radius, b.radius * 2.f, b.radius * 2.f, fminf(b.alpha, 1.f));
		}
	if (lvBloomBase < 1.f) for (const BloomRc &r : blRects) { uint32_t a = (uint32_t)(fminf(fmaxf(r.alpha, 0.f), 1.f) * 255.f + 0.5f); plat_rect(r.x - cx, r.y - cy, r.w, r.h, 0xFFFFFF00u | a); } // CustomBloom components, after the BloomPoints
	if (lvBloomBase < 1.f && !blWhite.empty()) {
		blWhiteScr = blWhite; for (size_t i = 0; i < blWhiteScr.size(); i += 4) { blWhiteScr[i] -= cx; blWhiteScr[i + 1] -= cy; }
		plat_rects(blWhiteScr.data(), (int)(blWhiteScr.size() / 4), 0xFFFFFFFFu);
	}
	if (lvBloomBase < 1.f) { // EffectCutout: the mask is cut to 1 - Alpha inside the rect (CutoutBlendstate; every cutout of the port has Alpha 1, so the texels are cleared)
		const float s = (float)(VIEW_W / blDiv) / (float)VIEW_W;
		for (const Ent &e : ents) {
			float a; if (!lgCutoutOf(e, a) || a < 1.f) continue;
			const int x0 = (int)floorf(((float)e.l() - cx) * s + 0.5f), x1 = (int)floorf(((float)e.r() - cx) * s + 0.5f);
			const int y0 = (int)floorf(((float)e.t() - cy + (float)LG_TOP) * s + 0.5f), y1 = (int)floorf(((float)e.b() - cy + (float)LG_TOP) * s + 0.5f);
			const int l = std::max(x0, 0), t = std::max(y0, 0), r = std::min(x1, VIEW_W / blDiv), b = std::min(y1, (LG_H + blDiv - 1) / blDiv);
			if (r > l && b > t) plat_rt_clear_texels(l, t, r - l, b - t);
		}
	}
	blAppliedN = blPoints.size() + blRects.size() + blWhite.size(); blPoints.clear(); blRects.clear(); blWhite.clear();
	{ uint32_t a = (uint32_t)(fminf(fmaxf(lvBloomBase, 0.f), 1.f) * 255.f + 0.5f); plat_rect(-10.f, -10.f, 340.f, 200.f, 0xFFFFFF00u | a); } // Draw.Rect(-10, -10, 340, 200, White * Base)
	plat_rt_blit(blB, RT_BLIT_MASKRGB, 0.f, -(float)LG_TOP, (float)VIEW_W, (float)LG_H);   // BlurredScreenToMask
	plat_rt_base(blLevel); plat_rt_set(-1);
	for (int i = 0; (float)i < strength; i++) {                                            // AdditiveMaskToScreen, Color.White * (1 or the remainder)
		float num2 = ((float)i < strength - 1.f) ? 1.f : (strength - (float)i);
		plat_rt_blit(blA, RT_BLIT_ADDMASK, 0.f, -(float)LG_TOP, (float)VIEW_W, (float)LG_H, num2);
	}
}

// ---- ColorGrade
struct GradeLut { const uint8_t *px; }; // 256 x 16 RGBA
static inline void gradeSample(const uint8_t *lut, int R, int G, int B, float out[3]) { // one grade: ColorGrade.fx (decoded), R G B 0..255
	float fr = (float)R * (15.f / 255.f), fg = (float)G * (16.f / 255.f), fb = (float)B * (16.f / 255.f);
	int x0 = (int)fr; float tx = fr - (float)x0; if (x0 > 15) { x0 = 15; tx = 0.f; } int x1 = x0 < 15 ? x0 + 1 : 15;
	int y0 = (int)fg; float ty = fg - (float)y0; if (y0 > 15) { y0 = 15; ty = 0.f; } int y1 = y0 < 15 ? y0 + 1 : 15;
	int sA = (int)fb; float f = fb - (float)sA; if (sA > 15) { sA = 15; f = 0.f; } int sB = sA < 15 ? sA + 1 : 15;
	for (int c = 0; c < 3; c++) {
		float v[2];
		for (int s = 0; s < 2; s++) {
			int sl = s ? sB : sA;
			float a = lut[((size_t)y0 * 256 + sl * 16 + x0) * 4 + c], b = lut[((size_t)y0 * 256 + sl * 16 + x1) * 4 + c], d = lut[((size_t)y1 * 256 + sl * 16 + x0) * 4 + c], e = lut[((size_t)y1 * 256 + sl * 16 + x1) * 4 + c];
			v[s] = (a + (b - a) * tx) * (1.f - ty) + (d + (e - d) * tx) * ty;
		}
		out[c] = v[0] + (v[1] - v[0]) * f; // lrp(frac, next slice, slice)
	}
}
// ---- ColorGrade on the GPU for the grades that are per-channel curves (none, oldsite, hot, panicattack: checked per LUT strip, gradePerChannel). The LUT lookup is the fragment-lighting unit (plat_rt_grade_lut,
// platform.h; mapping measured on Azahar / OpenGL with the identity-LUT probe `gradetest 1` / `gradevar`): each channel is two passes whose raw tables are the curve sampled where the unit indexes it:
//   +axis light, levels >= 128: table[k] = F((k + 128) * 255 / 256)      -axis light, levels <= 127: table[k] = F((128 - k) * 255 / 256), k = 0: F(127.5)
// F(n) is the shader's curve at the (fractional) level n: the LUT strip interpolated linearly (R: x * 15 / 255, G and B: * 16 / 255, as gradeSample), blended between the two grades like the CPU pass.
// Used while glGradeGpu is on (default ON, autorun `gradegpu 0` = the CPU grade): Azahar / OpenGL matches the CPU formula to 1 / 255 on 256-level grey and colour ramps (mean 0.02), but that is an
// emulator; the unit's rounding on a console is not measured. Any grade that is not per-channel (reflection, templevoid, golden, cold, feelingdown, credits) and any failure uses the CPU pass where
// plat_rt_read_current() allows it (the 3DS default); elsewhere (a NO_GPU_READBACK build) such a frame is NOT graded, and no Level target is taken for it (ROADMAP.md).
bool glGradeGpu = true;
static bool gradePerChannel(const FxImg *g) {
	static std::map<const FxImg *, bool> memo; auto it = memo.find(g); if (it != memo.end()) return it->second;
	bool ok = g && g->kind == 0 && g->w == 256 && g->h == 16;
	for (int y = 0; ok && y < 16; y++) for (int sl = 0; ok && sl < 16; sl++) for (int x = 0; ok && x < 16; x++) for (int c = 0; ok && c < 3; c++) {
		int own = c == 0 ? x : c == 1 ? y : sl;
		const uint8_t *a = &g->px[((size_t)y * 256 + sl * 16 + x) * 4 + c];
		const uint8_t *b = &g->px[((size_t)(c == 1 ? y : 0) * 256 + (c == 2 ? sl : 0) * 16 + (c == 0 ? x : 0)) * 4 + c];
		(void)own; if (*a != *b) ok = false;
	}
	memo[g] = ok; return ok;
}
static bool gradeRunnable() {
	if (plat_rt_read_current()) return true; // the CPU pass takes every grade
	std::string fromN, toN; gradeActive(&fromN, &toN);
	const FxImg *to = fxFind(toN), *from = fxFind(fromN);
	return glGradeGpu && to && from && gradePerChannel(to) && gradePerChannel(from);
}
static float gradeCurveF(const FxImg *g, int c, float n) { // channel c of the strip at the level n (0..255, fractional), every other channel 0
	const uint8_t *lut = g->px; auto at = [&](int i) { return (float)lut[c == 0 ? ((size_t)0 * 256 + 0 * 16 + i) * 4 : c == 1 ? ((size_t)i * 256) * 4 + 1 : ((size_t)0 * 256 + i * 16) * 4 + 2]; };
	if (c == 0) { float f = n * (15.f / 255.f); int i0 = (int)f; float t = f - (float)i0; if (i0 > 15) { i0 = 15; t = 0.f; } int i1 = i0 < 15 ? i0 + 1 : 15; return at(i0) + (at(i1) - at(i0)) * t; }
	float f = n * (16.f / 255.f); int i0 = (int)f; float t = f - (float)i0; if (i0 > 15) { i0 = 15; t = 0.f; } int i1 = i0 < 15 ? i0 + 1 : 15; return at(i0) + (at(i1) - at(i0)) * t;
}
static bool gradeGpuRun(int srcRt, int dstRt, const FxImg *to, const FxImg *from, bool blend, float pct) { // dstRt := srcRt through the grade(s)
	if (!gradePerChannel(to) || !gradePerChannel(from) || srcRt < 0 || dstRt < 0) return false;
	static float P[768], M[768];
	auto F = [&](int c, float n) { n = fminf(fmaxf(n, 0.f), 255.f); float a = gradeCurveF(to, c, n); if (blend) a = a * pct + gradeCurveF(from, c, n) * (1.f - pct); return a / 255.f; };
	static const FxImg *cTo = nullptr, *cFrom = nullptr; static bool cBlend = false; static float cPct = 0.f; // P / M depend on these alone (the images are loaded once): kept while the grade is steady
	if (cTo != to || cFrom != from || cBlend != blend || cPct != pct) {
		cTo = to; cFrom = from; cBlend = blend; cPct = pct;
		for (int c = 0; c < 3; c++) for (int k = 0; k < 256; k++) { P[c * 256 + k] = F(c, (float)(k + 128) * 255.f / 256.f); M[c * 256 + k] = F(c, k == 0 ? 127.5f : (float)(128 - k) * 255.f / 256.f); }
	}
	plat_rt_set(dstRt); GlitchRun all = {0, 0, VIEW_W, plat_rt_height(srcRt), 0, 0, VIEW_W, plat_rt_height(srcRt)}; plat_rt_copy_runs(srcRt, &all, 1); // the alpha (and a fallback picture)
	bool ok = plat_rt_grade_lut(srcRt, P, M);
	plat_rt_set(-1);
	return ok;
}
static bool gradeGpu(const FxImg *to, const FxImg *from, bool blend, float pct) {
	if (!glGradeGpu || blLevel < 0) return false;
	if (blGradeTmp == -2) { blGradeTmp = plat_rt_create(VIEW_W, LG_H); if (blGradeTmp < 0) { blGradeTmp = -1; game_log("grade: no scratch target, CPU grade"); } }
	if (blGradeTmp < 0 || !gradeGpuRun(blLevel, blGradeTmp, to, from, blend, pct)) return false;
	plat_rt_set(blLevel); GlitchRun all = {0, 0, VIEW_W, LG_H, 0, 0, VIEW_W, LG_H}; plat_rt_copy_runs(blGradeTmp, &all, 1); plat_rt_set(-1);
	return true;
}
static void gradeApplyLevel() {
	std::string fromN, toN; if (!gradeActive(&fromN, &toN)) return;
	const FxImg *to = fxFind(toN), *from = fxFind(fromN); if (!to || !from) return;
	bool blend = from != to; float pct = blend ? fminf(fmaxf(cgEase, 0.f), 1.f) : 0.f;
	if (gradeGpu(to, from, blend, pct)) return;
	if (!plat_rt_read_current()) return; // the Level target is up for another pass (bloom, glitch, mirror mode): it stays ungraded
	static std::vector<uint32_t> buf; static uint32_t ckey[4096], cval[4096], cstamp[4096]; static uint32_t stamp = 0;
	buf.resize((size_t)VIEW_W * LG_H);
	if (!plat_rt_read(blLevel, buf.data())) return;
	stamp++;
	for (uint32_t &p : buf) {
		uint32_t key = p >> 8, h = (key * 2654435761u) >> 20; // direct-mapped cache on the colour: the pixel-art frames have few colours
		if (cstamp[h] == stamp && ckey[h] == key) { p = (cval[h] & 0xFFFFFF00u) | (p & 0xFFu); continue; }
		float a[3], b[3];
		int R = (key >> 16) & 255, G = (key >> 8) & 255, B = key & 255;
		gradeSample(to->px, R, G, B, a);
		if (blend) { gradeSample(from->px, R, G, B, b); for (int c = 0; c < 3; c++) a[c] = a[c] * pct + b[c] * (1.f - pct); } // lrp(percent, to, from)
		uint32_t o = ((uint32_t)(a[0] + 0.5f) << 24) | ((uint32_t)(a[1] + 0.5f) << 16) | ((uint32_t)(a[2] + 0.5f) << 8);
		ckey[h] = key; cval[h] = o; cstamp[h] = stamp; p = o | (p & 0xFFu);
	}
	plat_rt_write(blLevel, buf.data());
}
// ---- Glitch.Apply(Level, glitchTimer * 2, glitchSeed, 2 PI): Effects/Glitch.xnb (decoded, ps_2_0), run on the CPU over a read-back of the Level target (no pixel shaders on the 3DS GPU).
// Every quantity but the sampled column depends on the row only (uv.y), so it is computed per row:
//   s = sin(uv.y * amplitude + timer); g = |max(minimum(-1), s)| * glitch; bands = max(1, floor(g * 16));
//   rnd = frac(sin(seed * 12.9898 + bands * 78.233) * 43758.5469)            (the classic hash; both sin() arguments are range-reduced to [-PI, PI) as in the shader)
//   u = clamp(uv.x + (rnd * 0.1 - 0.05) * g, 0, 1); the sample position is snapped to the centre of a `bands`-pixel block: (floor(u * dim / bands) + 0.5) * bands / dim (x and y), point + clamp
//   out = tex + 0.25 * g * tex.a * (rnd, frac(rnd + 0.34), frac(rnd + 0.66), 1)
// c6 is decoded: the effect's pre-shader (FXLC) is two scalar `rcp` ops, c6.x = 1 / dimensions.x and c6.y = 1 / dimensions.y; dimensions = the Level target's viewport = 320 x 180 (Glitch.Apply reads the
// viewport while the 320 x 180 Level target is set). float32 sin() / frac() on the CPU against the GPU's ps_2_0 precision: the hash input is range reduced exactly as the shader does.
static void glitchCpu() {
	static std::vector<uint32_t> G, O; size_t n = (size_t)VIEW_W * LG_H; G.resize(n); O.resize(n);
	if (!plat_rt_read(blLevel, G.data())) return;
	const float TWO_PI = 6.2831855f, W = (float)VIEW_W, H = 180.f, timer = glitchTimer * 2.f;
	auto reduce = [&](float a) { float f = a * 0.15915494f + 0.5f; f -= floorf(f); return f * TWO_PI - 3.1415927f; };
	auto cl8 = [](float v) { return (uint32_t)(v < 0.f ? 0.f : v > 255.f ? 255.f : v + 0.5f); };
	for (int y = 0; y < LG_H; y++) {
		float uvy = ((float)(y - LG_TOP) + 0.5f) / H;
		float g = fabsf(fmaxf(-1.f, sinf(reduce(uvy * TWO_PI + timer)))) * glitchValue;
		float bands = fmaxf(1.f, floorf(g * 16.f));
		float rnd = sinf(reduce(glitchSeed * 12.9898f + bands * 78.233f)) * 43758.5469f; rnd -= floorf(rnd);
		float rg = rnd + 0.34f; rg -= floorf(rg); float rb = rnd + 0.66f; rb -= floorf(rb);
		float off = (rnd * 0.1f - 0.05f) * g;
		float syv = (floorf(uvy * H / bands) + 0.5f) * bands / H; int sy = (int)floorf(syv * H) + LG_TOP; sy = sy < 0 ? 0 : sy >= LG_H ? LG_H - 1 : sy;
		for (int x = 0; x < VIEW_W; x++) {
			float u = ((float)x + 0.5f) / W + off; u = u < 0.f ? 0.f : u > 1.f ? 1.f : u;
			float sxu = (floorf(u * W / bands) + 0.5f) * bands / W; int sx = (int)floorf(sxu * W); sx = sx < 0 ? 0 : sx >= VIEW_W ? VIEW_W - 1 : sx;
			uint32_t t = G[(size_t)sy * VIEW_W + sx]; float a = (float)(t & 255u) / 255.f, k = 255.f * 0.25f * g * a;
			O[(size_t)y * VIEW_W + x] = (cl8((float)(t >> 24) + k * rnd) << 24) | (cl8((float)((t >> 16) & 255u) + k * rg) << 16) | (cl8((float)((t >> 8) & 255u) + k * rb) << 8) | cl8((float)(t & 255u) * (1.f + 0.25f * g));
		}
	}
	plat_rt_write(blLevel, O.data());
}
// GPU pass (default; glGpuOn): the same row maths, then blends. Every parameter depends on the ROW only, so a row is cut into runs of destination pixels that read one source texel
// (a block, `bands` wide: a 1-texel source rect stretched over the run) or a shifted stretch of the source row (bands == 1: x + shift): plat_rt_copy_runs into a second target in one batch, the noise
// term (dst += k * dst.a, k = 0.25 * g * (rnd, frac(rnd + .34), frac(rnd + .66), 1)) as one 1-pixel-high coloured row per row (plat_rt_add_rows), then the result is copied back. The 8-bit row
// colour k is the only rounding that the CPU pass does not have (under 1 / 255).
bool glGpuOn = true;
static bool glitchGpu() {
	if (blGlitchTmp == -2) { blGlitchTmp = plat_rt_create(VIEW_W, LG_H); if (blGlitchTmp < 0) { blGlitchTmp = -1; game_log("glitch: no scratch target, CPU pass"); } }
	if (blGlitchTmp < 0) return false;
	static std::vector<GlitchRun> runs; static std::vector<uint32_t> rowK; runs.clear(); rowK.assign((size_t)LG_H, 0u);
	const float TWO_PI = 6.2831855f, W = (float)VIEW_W, H = 180.f, timer = glitchTimer * 2.f;
	auto reduce = [&](float a) { float f = a * 0.15915494f + 0.5f; f -= floorf(f); return f * TWO_PI - 3.1415927f; };
	auto q8 = [](float v) { return (uint32_t)(v < 0.f ? 0.f : v > 1.f ? 255.f : v * 255.f + 0.5f); };
	const int st = fxPassApprox(FXP_DISTORT) ? 2 : 1; // Approximate: rows in pairs
	for (int y = 0; y < LG_H; y += st) {
		float uvy = ((float)(y - LG_TOP) + 0.5f * (float)st) / H;
		float g = fabsf(fmaxf(-1.f, sinf(reduce(uvy * TWO_PI + timer)))) * glitchValue;
		float bands = fmaxf(1.f, floorf(g * 16.f));
		float rnd = sinf(reduce(glitchSeed * 12.9898f + bands * 78.233f)) * 43758.5469f; rnd -= floorf(rnd);
		float rg = rnd + 0.34f; rg -= floorf(rg); float rb = rnd + 0.66f; rb -= floorf(rb);
		float off = (rnd * 0.1f - 0.05f) * g;
		float syv = (floorf(uvy * H / bands) + 0.5f) * bands / H; int sy = (int)floorf(syv * H) + LG_TOP; sy = sy < 0 ? 0 : sy >= LG_H ? LG_H - 1 : sy;
		if (st == 2) sy &= ~1;
		auto sxOf = [&](int x) { float u = ((float)x + 0.5f) / W + off; u = u < 0.f ? 0.f : u > 1.f ? 1.f : u; float sxu = (floorf(u * W / bands) + 0.5f) * bands / W; int sx = (int)floorf(sxu * W); return sx < 0 ? 0 : sx >= VIEW_W ? VIEW_W - 1 : sx; };
		// The ends of the runs by bisection, not pixel by pixel: sxOf never decreases along a row (every step of it is monotone), and in a shifted stretch (bands 1, the shift away from a texel edge) it
		// stays x + shift up to the clamp at the right edge.
		const float tOff = 0.5f + off * W, fOff = tOff - floorf(tOff); const bool clean = bands == 1.f && fOff > 0.002f && fOff < 0.998f;
		auto runEnd = [&](int x, int sx0, int step) { int a = x + 1, b = VIEW_W; while (a < b) { int mid = (a + b) >> 1; if (sxOf(mid) == sx0 + step * (mid - x)) a = mid + 1; else b = mid; } return a - x; };
		for (int x = 0; x < VIEW_W;) {
			int sx0 = sxOf(x), len = 1;
			if (x + 1 < VIEW_W) {
				int sx1 = sxOf(x + 1);
				if (sx1 == sx0 + 1) { // a shifted stretch
					if (clean) len = runEnd(x, sx0, 1); else while (x + len < VIEW_W && sxOf(x + len) == sx0 + len) len++;
					runs.push_back({sx0, sy, len, st, x, y, len, st}); x += len; continue; }
				if (sx1 == sx0) len = runEnd(x, sx0, 0); // one texel over the run
			}
			runs.push_back({sx0, sy, 1, st, x, y, len, st}); x += len;
		}
		for (int k = 0; k < st; k++) rowK[(size_t)(y + k)] = (q8(0.25f * g * rnd) << 24) | (q8(0.25f * g * rg) << 16) | (q8(0.25f * g * rb) << 8) | q8(0.25f * g);
	}
	if (runs.size() > 4000) return false; // citro2d draws at most 8192 quads per frame, shared with the whole game: a mosaic this fine (bands >= 2 on many rows) goes to the CPU pass
	plat_rt_set(blGlitchTmp);
	plat_rt_copy_runs(blLevel, runs.data(), (int)runs.size());
	plat_rt_add_rows(rowK.data(), 0, LG_H);
	plat_rt_set(blLevel);
	GlitchRun all = {0, 0, VIEW_W, LG_H, 0, 0, VIEW_W, LG_H};
	plat_rt_copy_runs(blGlitchTmp, &all, 1);
	plat_rt_set(-1);
	return true;
}
void glitchApplyLevel() {
	if (!glitchWanted() || blLevel < 0) return;
	if (glGpuOn && glitchGpu()) return;
	if (plat_rt_read_current()) glitchCpu(); // else (3DS, no scratch target or too fine a mosaic): no glitch this frame
}
// host dev (GLSELF=1): the GPU pass against the CPU pass on a random Level target
void glitchSelfTest() {
	if (blLevel < 0) { blLevel = plat_rt_create(VIEW_W, LG_H); }
	if (blLevel < 0) { printf("glitch selftest: no target\n"); return; }
	settings.DisableFlashes = 0; settings.FxSet |= 1 << FXP_DISTORT; settings.FxVal |= 1 << FXP_DISTORT;
	uint32_t s = 4242u; auto r = [&]() { s = s * 1664525u + 1013904223u; return s >> 8; };
	plat_rt_set(blLevel); plat_rt_clear(0xFF000000u >> 0 ? 0x101030FFu : 0u);
	for (int i = 0; i < 300; i++) rect((float)(int)(r() % 320), (float)(int)(r() % 190) - 6.f, (float)(2 + r() % 40), (float)(2 + r() % 20), (r() << 8) | (r() % 4 == 0 ? 128u + r() % 120u : 255u));
	plat_rt_set(-1);
	std::vector<uint32_t> snap((size_t)VIEW_W * LG_H), A(snap.size()), B(snap.size()); plat_rt_read(blLevel, snap.data());
	const float vals[3] = {0.03f, 0.075f, 0.2f};
	for (int t = 0; t < 3; t++) {
		glitchValue = vals[t]; glitchTimer = 1.7f + (float)t; glitchSeed = 0.37f + 0.2f * (float)t;
		glitchCpu(); plat_rt_read(blLevel, A.data());
		plat_rt_write(blLevel, snap.data());
		if (!glitchGpu()) { printf("glitch selftest: no scratch target\n"); return; } plat_rt_read(blLevel, B.data());
		plat_rt_write(blLevel, snap.data());
		long dif = 0, big = 0, changed = 0; int mx = 0;
		for (size_t i = 0; i < A.size(); i++) { if (A[i] != snap[i]) changed++; int d = 0; for (int sh = 0; sh < 32; sh += 8) d = std::max(d, abs((int)((A[i] >> sh) & 255u) - (int)((B[i] >> sh) & 255u))); if (d) dif++; if (d > 2) big++; mx = std::max(mx, d); }
		printf("glitch selftest (value %.3f): CPU changed %ld px | differing %ld | >2: %ld | max channel diff %d\n", glitchValue, changed, dif, big, mx);
	}
}
// ---- debug: the 256-level ramp through the GPU grade (autorun `gradetest <mode>`). 16 x 16 blocks of 20 x 11 px, block n = row * 16 + col holds the grey level n.
// mode 1: the identity PROBE (raw LUT entry i = i / 255): the colour of block n is then the continuous LUT index the unit used for the input level n, over 255; mode 3: the ramp itself.
int gradeTestMode = 0;
void gradeTestDraw() {
	static int rtA = -2, rtB = -2;
	if (rtA == -2) { rtA = plat_rt_create(VIEW_W, 180); rtB = plat_rt_create(VIEW_W, 180); }
	if (rtA < 0 || rtB < 0) return;
	plat_rt_set(rtA); plat_rt_clear(0x000000FFu);
	const bool colour = gradeTestMode == 6 || gradeTestMode == 7 || (gradeTestMode >= 8 && (gradeTestMode & 1) == 1); // 6 / 7 and the odd modes from 9: block n = (n, 255 - n, (2 n) & 255)
	for (int n = 0; n < 256; n++) { uint32_t r = (uint32_t)n, g = colour ? (uint32_t)(255 - n) : (uint32_t)n, b = colour ? (uint32_t)((2 * n) & 255) : (uint32_t)n; rect((float)((n % 16) * 20), (float)((n / 16) * 11), 20.f, 11.f, (r << 24) | (g << 16) | (b << 8) | 0xFFu); }
	plat_rt_set(rtB); plat_rt_clear(0x000000FFu);
	if (gradeTestMode == 1 || gradeTestMode == 4 || gradeTestMode == 6) {
		static float raw[768]; for (int c = 0; c < 3; c++) for (int i = 0; i < 256; i++) raw[c * 256 + i] = gradeTestMode == 4 ? 0.5f : (float)i / 255.f; // 1 / 6: identity table (the output is the continuous LUT index), 4: constant 0.5
		if (!plat_rt_grade_lut(rtA, raw, raw)) game_log("gradetest: plat_rt_grade_lut refused");
	} else if (gradeTestMode >= 8) { // 8 / 9: oldsite, 10 / 11: hot, 12 / 13: panicattack (even: grey source, odd: colour source)
		static const char *names[3] = {"oldsite", "hot", "panicattack"}; const FxImg *g = fxFind(names[((gradeTestMode - 8) / 2) % 3]);
		if (!g || !gradeGpuRun(rtA, rtB, g, g, false, 0.f)) game_log("gradetest: grade run refused");
	}
	plat_rt_set(-1);
	plat_rt_blit((gradeTestMode == 3 || gradeTestMode == 7) ? rtA : rtB, RT_BLIT_OVER, 0.f, 0.f, (float)VIEW_W, 180.f);
}
// ---- ColorGrade, Approximate mode (port option): no Level target, no read-back, no extra video memory. Per channel the grade is replaced by
// out = min(min(max(x - t, 0) * g, 1) + o, 1), drawn as up to three flat quads (two for most grades) over the world on the screen (subtract t, multiply by g <= 2, add o).
// t, g, o are fitted once per grade to what the grade table does to greys (in the pixel-art scenes this lands far closer than an average over all
// colours: a desaturating grade keeps black black). What is lost: any mixing between channels (desaturation, hue shifts) and curve shapes.
// Grades that mix channels additionally pull every pixel toward grey before the curves (gradeFitGrey, k). That needs a finished pixel's three channels, so those
// frames go through the Level target and one six-stage TEV blit (plat_rt_blit_grade) replaces the quads; still no read-back. Hue shifts and curve shapes stay lost.
// Mean difference from the table in 8-bit levels over 720000 pixels of 8 real rooms, computed on the PC, without -> with the grey pull (ungraded in brackets):
// oldsite 0.8 (5.7), panicattack 2.3 (25), reflection 1.8 (13), hot 2.9 (13) (these four: no pull); cold 7.3 -> 7.0 (20), credits 8.6 -> 3.4 (9.8),
// feelingdown 10.4 -> 6.9 (13), templevoid 9.9 -> 4.5 (12), golden 10.8 -> 5.7 (15).
struct GradeFit { float t[3], g[3], o[3], k; }; // k: pull toward grey before the curves (0: none)
static GradeFit gradeFitLut(const uint8_t *lut, bool lift) { // lift false: o = 0, one quad less
	GradeFit f; f.k = 0.f;
	for (int c = 0; c < 3; c++) {
		float lv[17], tg[17];
		for (int i = 0; i < 17; i++) { int v = i * 255 / 16; float out[3]; gradeSample(lut, v, v, v, out); lv[i] = (float)v / 255.f; tg[i] = out[c] / 255.f; }
		float best = 1e30f; int bt = 0, bg = 100; // t and g in hundredths
		auto tryFit = [&](int ti, int gi) {
			float m[17], of = 0.f, e = 0.f;
			for (int i = 0; i < 17; i++) { m[i] = fminf(fmaxf(lv[i] - (float)ti * 0.01f, 0.f) * (float)gi * 0.01f, 1.f); of += tg[i] - m[i]; }
			of = lift ? fmaxf(0.f, of / 17.f) : 0.f;
			for (int i = 0; i < 17; i++) { float d = fminf(m[i] + of, 1.f) - tg[i]; e += d * d; }
			if (e < best) { best = e; bt = ti; bg = gi; f.t[c] = (float)ti * 0.01f; f.g[c] = (float)gi * 0.01f; f.o[c] = of; }
		};
		for (int ti = 0; ti <= 50; ti += 3) for (int gi = 20; gi <= 200; gi += 6) tryFit(ti, gi); // coarse, then around the best (once per grade)
		int ct = bt, cg = bg;
		for (int ti = std::max(0, ct - 2); ti <= std::min(50, ct + 2); ti++) for (int gi = std::max(20, cg - 5); gi <= std::min(200, cg + 5); gi++) tryFit(ti, gi);
	}
	return f;
}
// The grey pull of a fit: x' = x + k * (grey(x) - x), grey = 0.3 r + 0.59 g + 0.11 b, in front of the curves. Greys do not move, so the grey-axis fit above stays exact for them
// and k is fitted alone, against the table over a 9 x 9 x 9 grid of colours. It costs the Level target, so it is only used where it takes at least 4 levels off the RMS error over that grid.
static void gradeFitGrey(const uint8_t *lut, GradeFit &f) {
	static float tg[729][3]; float x[729][3], grey[729];
	for (int i = 0; i < 729; i++) {
		int v[3] = {(i / 81) * 255 / 8, ((i / 9) % 9) * 255 / 8, (i % 9) * 255 / 8}; gradeSample(lut, v[0], v[1], v[2], tg[i]);
		for (int c = 0; c < 3; c++) { x[i][c] = (float)v[c] / 255.f; tg[i][c] /= 255.f; }
		grey[i] = 0.3f * x[i][0] + 0.59f * x[i][1] + 0.11f * x[i][2];
	}
	auto rms = [&](float k) { float e = 0.f; for (int i = 0; i < 729; i++) for (int c = 0; c < 3; c++) { float y = x[i][c] + k * (grey[i] - x[i][c]), d = fminf(fminf(fmaxf(y - f.t[c], 0.f) * f.g[c], 1.f) + f.o[c], 1.f) - tg[i][c]; e += d * d; } return sqrtf(e / (729.f * 3.f)) * 255.f; };
	const float none = rms(0.f); float best = none; int bk = 0; // k in hundredths
	auto tryK = [&](int ki) { float e = rms((float)ki * 0.01f); if (e < best) { best = e; bk = ki; } };
	for (int ki = 5; ki <= 100; ki += 5) tryK(ki);
	for (int ki = std::max(0, bk - 4), hi = std::min(100, bk + 4); ki <= hi; ki++) tryK(ki);
	f.k = none - best >= 4.f ? (float)bk * 0.01f : 0.f;
}
static const GradeFit *gradeFitFor(const std::string &name) {
	static std::map<std::string, GradeFit> fits;
	auto it = fits.find(name); if (it != fits.end()) return &it->second;
	const FxImg *img = fxFind(name); if (!img || img->w != 256 || img->h != 16) return nullptr;
	GradeFit f = gradeFitLut(img->px, true);
	if (fmaxf(f.o[0], fmaxf(f.o[1], f.o[2])) < 0.02f) f = gradeFitLut(img->px, false); // a lift of under 5 levels is not worth a full-screen quad: fit without it
	gradeFitGrey(img->px, f);
	return &(fits[name] = f);
}
static uint32_t gradeQuadColor(const float v[3], float scale) {
	uint32_t c = 0xFFu; for (int k = 0; k < 3; k++) { int n = (int)(v[k] * scale * 255.f + 0.5f); c |= (uint32_t)(n < 0 ? 0 : n > 255 ? 255 : n) << (24 - 8 * k); } return c;
}
static bool gradeApproxFit(GradeFit &f) { // the fit of this frame (a grade fade interpolates the two)
	std::string fromN, toN;
	if (!fxPassApprox(FXP_GRADE) || !gradeActive(&fromN, &toN)) return false;
	const GradeFit *to = gradeFitFor(toN), *from = gradeFitFor(fromN); if (!to) return false;
	f = *to;
	if (from && from != to) { float pct = fminf(fmaxf(cgEase, 0.f), 1.f); for (int c = 0; c < 3; c++) { f.t[c] = to->t[c] * pct + from->t[c] * (1.f - pct); f.g[c] = to->g[c] * pct + from->g[c] * (1.f - pct); f.o[c] = to->o[c] * pct + from->o[c] * (1.f - pct); } f.k = to->k * pct + from->k * (1.f - pct); }
	return true;
}
bool g_gradeNoGrey = false; // debug / host comparisons: the Approximate grade without its grey pull
static bool approxGreyWanted() { GradeFit f; return !g_gradeNoGrey && gradeApproxFit(f) && f.k > 0.f; } // the grey pull needs the colour channels of a finished pixel: the world goes into the Level target
static bool approxInBlit = false; // this frame's Level blit already applied the Approximate grade
void gradeApproxApply() {
	if (approxInBlit) { approxInBlit = false; return; }
	GradeFit f; if (!gradeApproxFit(f)) return;
	bool sub = false, gain = false, add = false;
	for (int c = 0; c < 3; c++) { sub |= f.t[c] >= 0.5f / 255.f; gain |= fabsf(f.g[c] - 1.f) >= 0.005f; add |= f.o[c] >= 0.5f / 255.f; }
	if (!sub && !gain && !add) return;
	bool zoom = plat_zoomOn; plat_zoomOn = false; // the quads cover what the Level target would have covered; the world under them is already zoomed
	auto quad = [](int mode, uint32_t c) { plat_blend_mode(mode); rect(0.f, -(float)LG_TOP, (float)VIEW_W, (float)LG_H, c); };
	if (sub) quad(PB_SUB, gradeQuadColor(f.t, 1.f));
	if (gain) quad(PB_GAIN2, gradeQuadColor(f.g, 0.5f)); // a channel with gain 1 draws 128 / 255: x 1.004
	if (add) quad(PB_ADD, gradeQuadColor(f.o, 1.f));
	plat_blend_mode(PB_NORMAL); plat_zoomOn = zoom;
}
// end of the Level target: ColorGrade, then it goes over the screen (with the view zoom)
void bloomEnd() {
	plat_rt_base(-1); plat_rt_set(-1);
	if (fxPassOn(FXP_GRADE) && !fxPassApprox(FXP_GRADE)) gradeApplyLevel();
	const bool flip = assists().MirrorMode != 0; // SpriteEffects.FlipHorizontally when MirrorMode (Level.Render)
	GradeFit f; approxInBlit = approxGreyWanted() && gradeApproxFit(f) && plat_rt_blit_grade(blLevel, 0.f, -(float)LG_TOP, (float)VIEW_W, (float)LG_H, flip, f.k, f.t, f.g, f.o);
	if (!approxInBlit) plat_rt_blit(blLevel, RT_BLIT_OVER, 0.f, -(float)LG_TOP, (float)VIEW_W, (float)LG_H, 1.f, flip);
	fxBaseRt = -1;
}
