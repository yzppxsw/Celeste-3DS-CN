// styleground_fx.cpp - the rest of the stylegrounds the chapters use, ported from Celeste/StarsBG.cs, Godrays.cs, HeatWave.cs, MirrorFG.cs, ReflectionFG.cs, Petals.cs,
// CoreStarsFG.cs, NorthernLights.cs and FinalBossStarfield.cs. Display only; randomness comes from the private decoRnd stream.
// HeatWave: Level.NextColorGrade / SnapColorGrade, Distort.WaterAlpha / WaterSineDirection and RenderDisplacement (the heat haze, run by distort.cpp) are ported.
// NorthernLights' GaussianBlur pass over its buffer runs on the GPU (northernLightsBlurGpu: three point-sampled additive taps, option FXP_NLBLUR); the CPU version (northernLightsBlur) is the fallback.
#include "game_internal.h"

float styMod(float x, float m) { return fmodf(fmodf(x, m) + m, m); }
void styPixel(float x, float y, uint32_t rgb00, int a) { // Draw.Rect(position, 1, 1, color): the 1x1 quad covers the pixel whose centre it contains
	if (a <= 0) return;
	rect(ceilf(x - 0.5f), ceilf(y - 0.5f), 1.f, 1.f, rgb00 | (uint32_t)(a > 255 ? 255 : a));
}
// VertexPositionColor triangles: the vertices sample the white block of the atlas ('jn/px'), colour = premultiplied vertex colour
void styTris(const PVtx *v, int n) {
	static int px = -2; if (px == -2) px = findSub("jn/px");
	if (px < 0 || n < 3) return;
	const Sub &u = subs[px]; std::vector<PVtx> t(v, v + n);
	for (PVtx &p : t) { p.u = (float)(u.x + 5); p.v = (float)(u.y + 5); }
	plat_tris(u.page, t.data(), n);
}
PVtx styVtx(float x, float y, float r, float g, float b, float a) { PVtx p; p.x = x; p.y = y; p.u = p.v = 0.f; p.r = r; p.g = g; p.b = b; p.a = a; return p; }
float styLerpAngleApproach(float val, float target, float maxMove) { // Calc.AngleApproach
	float d = target - val; while (d > (float)M_PI) d -= 6.2831855f; while (d < -(float)M_PI) d += 6.2831855f;
	if (fabsf(d) < maxMove) return target;
	return val + fmaxf(-maxMove, fminf(maxMove, d));
}

// ------------------------------------------------------------------ StarsBG (stars) - the Old Site's sky
static StyReg regStars("stars", [](const StyAttrs &) -> Backdrop * { return new StarsBG; });

// ------------------------------------------------------------------ Godrays
static StyReg regGodrays("godrays", [](const StyAttrs &) -> Backdrop * { return new Godrays; });

// ------------------------------------------------------------------ the 50-particle pixel fields: MirrorFG, ReflectionFG, CoreStarsFG, HeatWave
// Their Update calls particles[i].Direction.Rotate(...) as a statement: Calc.Rotate returns the rotated vector, so the original never turns the direction.
static StyReg regMirrorFG("mirrorfg", [](const StyAttrs &) -> Backdrop * { return new MirrorFG; });
static StyReg regReflectionFG("reflectionfg", [](const StyAttrs &) -> Backdrop * { return new ReflectionFG; });
static StyReg regCoreStarsFG("corestarsfg", [](const StyAttrs &) -> Backdrop * { return new CoreStarsFG; });

  // fxlevel.cpp
float distortWaterAlpha = 1.f, distortWaterSineDir = 1.f; // Distort.WaterAlpha, Distort.WaterSineDirection (a static in the original: HeatWave sets -1 and nothing ever sets it back)
bool heatWaveDisplacing() { HeatWave *h = styFg.get<HeatWave>(); return h && h->heat > 0.f; } // HeatWave.RenderDisplacement draws only while heat > 0
static StyReg regHeatWave("heatwave", [](const StyAttrs &) -> Backdrop * { return new HeatWave; });

// ------------------------------------------------------------------ Petals
static StyReg regPetals("petals", [](const StyAttrs &) -> Backdrop * { return new Petals; });

// ------------------------------------------------------------------ NorthernLights (Reflection's sky)
// BeforeRender: GaussianBlur.Blur(buffer, TempA, buffer, fade 0, clear false, Samples.Five, sampleScale 0.25, Direction.Vertical). The horizontal
// pass is a plain copy; the vertical one is GaussianBlur5 (taps -4, -2, 0, +2, +4 texels weighted 0.15, 0.2, 0.3, 0.2, 0.15) at a quarter
// texel per step with PointClamp: the taps land on rows y - 1, y (the -0.5 tap rounds onto it), y, y + 1, y + 1, so a row becomes
// 0.15 * row(y - 1) + 0.5 * row(y) + 0.35 * row(y + 1). The buffer is opaque (the gradient), so the blend over the old contents is a copy.
void northernLightsBlur(int rt) {
	static std::vector<uint32_t> src, dst;
	src.resize(320 * 180); dst.resize(320 * 180);
	if (!plat_rt_read_current() || !plat_rt_read(rt, src.data())) return; // no current read-back (3DS): the sky stays unblurred
	for (int y = 0; y < 180; y++) {
		const uint32_t *a = &src[(size_t)(y > 0 ? y - 1 : 0) * 320], *b = &src[(size_t)y * 320], *c = &src[(size_t)(y < 179 ? y + 1 : 179) * 320];
		for (int x = 0; x < 320; x++) {
			uint32_t o = 0;
			for (int s = 24; s >= 0; s -= 8) { // 0.15 / 0.5 / 0.35 in 16-bit fixed point (9830 / 32768 / 22938, sum 65536)
				uint32_t v = 9830u * ((a[x] >> s) & 255) + 32768u * ((b[x] >> s) & 255) + 22938u * ((c[x] >> s) & 255);
				o |= ((v + 32768u) >> 16) << s;
			}
			dst[(size_t)y * 320 + x] = o;
		}
	}
	plat_rt_write(rt, dst.data());
}
// GPU version of the same pass: row y = 0.15 * row(y - 1) + 0.5 * row(y) + 0.35 * row(y + 1) with the rows clamped to the image. Three additive point-sampled taps per row band,
// the weights as 8-bit blend constants 38 / 128 / 89 (sum 255); the first and last row fold the clamped tap into the middle one (38 + 128 = 166, 128 + 89 = 217). Each tap is
// rounded to 8 bits when it is added (the CPU path rounds once, 16-bit fixed point): up to about 1.5 / 255 difference per channel. The current target is  (cleared by the caller).
bool northernLightsBlurGpu(int src, int dst) {
	if (src < 0 || dst < 0 || src == dst) return false;
	static const float off3[3] = {-1.f, 0.f, 1.f}, w3[3] = {38.f / 255.f, 128.f / 255.f, 89.f / 255.f};
	static const float offT[2] = {0.f, 1.f}, wT[2] = {166.f / 255.f, 89.f / 255.f}, offB[2] = {-1.f, 0.f}, wB[2] = {38.f / 255.f, 217.f / 255.f};
	plat_rt_set(dst);
	plat_rt_blur_rows(src, 1, 179, 3, off3, w3);
	plat_rt_blur_rows(src, 0, 1, 2, offT, wT);
	plat_rt_blur_rows(src, 179, 180, 2, offB, wB);
	return true;
}
void NorthernLights::Strand::reset(float startPercent) {
	percent = startPercent; duration = decoRandRange(12.f, 32.f); alpha = 0.f; nodes.clear();
	float x = (float)(-40 + decoRandI(100)), y = (float)(40 + decoRandI(50));
	float num = decoRandF(); uint32_t c0 = pick();
	for (int i = 0; i < 40; i++) {
		Node n; n.x = x; n.y = y; n.texOff = num; n.height = (float)(10 + decoRandI(70));
		n.topAlpha = decoRandRange(0.3f, 0.8f); n.bottomAlpha = decoRandRange(0.5f, 1.f); n.sineOffset = decoRandF() * ((float)M_PI * 2.f);
		uint32_t c1 = pick(); float t = decoRandRange(0.f, 0.3f);
		n.color = colorLerp(c0 | 0xFF, c1 | 0xFF, t) & 0xFFFFFF00u;
		num += decoRandRange(0.02f, 0.2f);
		x += (float)(4 + decoRandI(16)); y += (float)(-15 + decoRandI(30));
		nodes.push_back(n);
	}
}
static StyReg regNorthernLights("northernlights", [](const StyAttrs &) -> Backdrop * { return new NorthernLights; });

// ------------------------------------------------------------------ FinalBossStarfield (bossStarField)
static StyReg regBossStarfield("bossstarfield", [](const StyAttrs &) -> Backdrop * { return new FinalBossStarfield; });
