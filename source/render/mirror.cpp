// mirror.cpp - MirrorSurface / MirrorReflection / MirrorSurfaces (Celeste 1.4.0.0). COSMETIC (FXP_MIRROR, default off, heavy).
//
// Original (MirrorSurfaces, Depth 9490, BeforeRender): GameplayBuffers.MirrorSources (384 x 244) <- every MirrorReflection entity's Render() with the matrix Translate(32, 32) * Camera,
// back to front; GameplayBuffers.MirrorMasks (384 x 244) <- every MirrorSurface.OnRender (a mask texture / rect tinted with ReflectionColor = (0.5 + clamp(offX / 32) * 0.5, 0.5 + clamp(offY / 32) * 0.5, 0, 1));
// the result target (320 x 180) <- the masks drawn at (-32, -32) through Effects/Mirrors.fx (ps_2_0, decoded from Mirrors.xnb):
//   m = mask(uv); off = floor((m.rg - 0.5) * 64) pixels; s = source(uv + off * pixel)  (point sampling, clamped)
//   out.rgb = s.rgb * m.a * (0.75, 0.75, 1.4); out.a = s.a * m.a        (m is the premultiplied value as stored; the colour is not clamped to the alpha)
// MirrorSurfaces.Render draws the result at the floored camera with White * 0.5.
// Port: the same two 384 x 244 targets; the shader pass runs on the CPU over read-backs (a texture lookup at a computed address has no PICA200 equivalent), the output is written back
// into the mask target and blitted at (-32, -32) with alpha 0.5. Surfaces: TempleMirror (rect inset 2, reflectX / reflectY from the entity record), the mirrormasks/ decals (decalfx.cpp kind 6,
// Decal.MakeMirror / MakeMirrorSpecialCase: their offsets come from Calc.Random in the original, here from a position hash), TempleMirrorPortal.Bg (objects/temple/portal/reflection00-15).
// Reflections: Player, Seeker, PlayerSeeker, Refill, Booster, Key, TheoCrystal, HeartGem, NPC (talk NPCs), Strawberries, TrailManager snapshots, Level.ParticlesFG (all MirrorReflection components of the original).
// Also reflected: cutscene Actors that are NPCs (theo / granny / oshiro; the invisible Theo of NPC05_Theo_Mirror too), Blade spinners, entities up to 40 px outside the view (drawCullPad).
// NOT reflected: FakeHeart (the entity does not exist in the port), Badeline (BadelineDummy has no MirrorReflection).
// GPU path (default; mrGpuOn): the CPU loop is replaced by blends. The shader's offset is constant per surface (it is the surface's ReflectionColor, quantised to 8 bits, times mask alpha),
// so each surface is done on its own: its mask is drawn into a scratch target U (rect cleared first), U := the SOURCE rect shifted by the offset * U.alpha (plat_rt_mul_dsta), and that rect is composited
// over the result target; then the result's rgb is scaled by (0.75, 0.75, 1.4) (plat_rt_mirror_tint) and blitted with alpha 0.5. Differences from the CPU pass: where surfaces overlap the original
// blends their offsets in the mask target, here the later surface wins (painter's order); semi-transparent mask pixels use their own surface's offset; the colour constants are 8-bit.
// The CPU pass stays as the fallback (scratch target not allocated).
// Cost (CPU path): two 512 x 256 VRAM targets (about 1 MB), read-backs of 2 x 375 KB, a 57 600 pixel loop (transparent mask pixels cost one load). Only while a surface is in view and the pass is on.
#include "game_internal.h"
#include <functional>
static const int MR_W = 384, MR_H = 244, MR_PAD = 32;
static int mrSrc = -2, mrMask = -2, mrU = -2, mrIdle = 0; static bool mrFailed = false;
bool mrGpuOn = true; // the GPU pass (see the header); false = the CPU loop
static void mirrorFree() { if (mrSrc >= 0) plat_rt_free(mrSrc); if (mrMask >= 0) plat_rt_free(mrMask); if (mrU >= 0) plat_rt_free(mrU); mrSrc = mrMask = mrU = -2; mrFailed = false; }
static uint32_t mrColor(float ox, float oy) { // MirrorSurface.ReflectionColor as an RGBA tint
	auto q = [](float v) { return (uint32_t)(fminf(fmaxf(v, 0.f), 1.f) * 255.f + 0.5f); };
	return (q(0.5f + fminf(fmaxf(ox / 32.f, -1.f), 1.f) * 0.5f) << 24) | (q(0.5f + fminf(fmaxf(oy / 32.f, -1.f), 1.f) * 0.5f) << 16) | 0xFFu;
}
static uint32_t mrRng(uint32_t &s) { s = s * 1664525u + 1013904223u; return s >> 8; }
static float mrRange(uint32_t &s, int a, int b) { return (float)(a + (int)(mrRng(s) % (uint32_t)(b - a))); } // Calc.Random.Range(int, int)
static float mrFloat(uint32_t &s) { return (float)(mrRng(s) & 0xFFFF) / 65536.f; }
static void mirrorDecalOffsets(DecalFx &f, float x, float y) { // Decal.MakeMirror / MakeMirrorSpecialCase: one offset per mask
	uint32_t s = ((uint32_t)(int)x * 73856093u) ^ ((uint32_t)(int)y * 19349663u) ^ 0x9E3779B9u; for (int i = 0; i < 3; i++) mrRng(s);
	int mode = (int)f.p[0]; size_t n = f.frames.size(); f.mox.assign(n, 0.f); f.moy.assign(n, 0.f);
	auto getOff = [&](float &ox, float &oy) { ox = mrRange(s, 5, 14) * ((mrRng(s) & 1) ? 1.f : -1.f); oy = mrRange(s, 2, 6) * ((mrRng(s) & 1) ? 1.f : -1.f); }; // GetMirrorOffset
	if (mode == 0) for (size_t i = 0; i < n; i++) getOff(f.mox[i], f.moy[i]);
	else if (mode == 1) { float bx, by; getOff(bx, by); for (size_t i = 0; i < n; i++) { f.mox[i] = bx + (-2.f + mrFloat(s) * 4.f); f.moy[i] = by + (-2.f + mrFloat(s) * 4.f); } }
	else for (size_t i = 0; i < n; i++) { // crystal_reflection: offset (-12, 2) + (-2..2, -2..2); masks 2 and 6 fixed
		float vx = -2.f + mrFloat(s) * 4.f, vy = -2.f + mrFloat(s) * 4.f; if (i == 2) { vx = 4.f; vy = 2.f; } else if (i == 6) { vx = -2.f; vy = 0.f; }
		f.mox[i] = -12.f + vx; f.moy[i] = 2.f + vy;
	}
}
static bool mrOverlapsView(float x, float y, float w, float h, float cx, float cy) { return x + w > cx - 8.f && x < cx + VIEW_W + 8.f && y + h > cy - 8.f && y < cy + VIEW_H + 8.f; }
// MirrorSurface.OnRender of everything in view; returns how many surfaces were drawn
// mrMode 0: draw the masks into the current target (CPU path); 1: GPU records (one scratch pass per surface); 2: only count the surfaces
static int mrMode = 0;
static void mrEmit(float bx, float by, float bw, float bh, uint32_t col, const std::function<void()> &fn) { // one MirrorSurface: box (game space relative to the camera), ReflectionColor, the mask draw
	if (mrMode == 0) { fn(); return; }
	if (mrMode == 2) return;
	int x0 = std::max((int)floorf(bx) + MR_PAD - 1, MR_PAD), y0 = std::max((int)floorf(by) + MR_PAD - 1, MR_PAD); // only the 320 x 180 result exists: the padding stays empty
	int x1 = std::min((int)ceilf(bx + bw) + MR_PAD + 1, MR_PAD + 320), y1 = std::min((int)ceilf(by + bh) + MR_PAD + 1, MR_PAD + 180);
	if (x1 <= x0 || y1 <= y0) return;
	int ox = (int)floorf(((float)(col >> 24) / 255.f - 0.5f) * 64.f), oy = (int)floorf(((float)((col >> 16) & 255u) / 255.f - 0.5f) * 64.f); // m.rg as the shader reads it
	int w = x1 - x0, h = y1 - y0;
	plat_rt_set(mrU); plat_rt_clear_texels(x0, y0, w, h);
	fn();                                                   // the mask: U.a = coverage inside the box
	plat_rt_mul_dsta(mrSrc, x0 + ox, y0 + oy, w, h, x0, y0); // U := source (shifted by the offset, always inside the 384 x 244 target: |offset| <= 32) * U.a
	plat_rt_set(mrMask);
	plat_rt_draw_sub_begin(); plat_rt_draw_sub(mrU, x0, y0, w, h, (float)(x0 - MR_PAD), (float)(y0 - MR_PAD)); plat_rt_draw_sub_end();
}
static void mrEmitSub(int sb, float x, float y, float ox, float oy, float scx, float scy, uint32_t col) { // mask.Draw...: the box of drawSub (virtual frame, pivot, scale)
	if (sb < 0) return;
	const Sub &u = subs[(size_t)sb]; float x0 = fminf(x - ox * scx, x + ((float)u.w - ox) * scx), y0 = fminf(y - oy * scy, y + ((float)u.h - oy) * scy);
	mrEmit(x0, y0, fabsf((float)u.w * scx), fabsf((float)u.h * scy), col, [=]() { drawSub(sb, x, y, ox, oy, scx, scy, col); });
}
static std::function<int()> mrTestSurfaces; // host dev (mirrorSelfTest): replaces the room's surfaces
static int mirrorMasksDraw(float cx, float cy) {
	if (mrTestSurfaces) return mrTestSurfaces();
	int n = 0;
	for (const Ent &e : ents) {
		if (e.removed) continue;
		if (e.type == E_TEMPLEMIRROR) { // TempleMirror: Draw.Rect(X + 2, Y + 2, w - 4, h - 4, ReflectionColor)
			if (!mrOverlapsView((float)e.x, (float)e.y, (float)e.w, (float)e.h, cx, cy)) continue;
			float ox = (float)(int8_t)(e.d.flags & 255), oy = (float)(int8_t)((e.d.flags >> 8) & 255);
			{ float rx = (float)e.x + 2.f - cx, ry = (float)e.y + 2.f - cy, rw = (float)e.w - 4.f, rh = (float)e.h - 4.f; uint32_t col = mrColor(ox, oy); mrEmit(rx, ry, rw, rh, col, [=]() { rect(rx, ry, rw, rh, col); }); n++; }
		} else if (e.type == E_PORTAL) { // TempleMirrorPortal.Bg: the 16 reflection textures, each with its own offset (10, 4) + (-4..4, -4..4)
			if (!mrOverlapsView((float)e.x - 64.f, (float)e.y - 40.f, 128.f, 80.f, cx, cy)) continue;
			uint32_t s = ((uint32_t)e.x * 73856093u) ^ ((uint32_t)e.y * 19349663u) ^ 0x51ED270Bu;
			for (int k = 0; k < 16; k++) {
				float ox = 10.f + mrRange(s, -4, 4), oy = 4.f + mrRange(s, -4, 4);
				char nm[56]; snprintf(nm, sizeof nm, "objects/temple/portal/reflection%02d", k); int sb = findSub(nm); if (sb < 0) break;
				mrEmitSub(sb, floorf((float)e.x - cx), floorf((float)e.y - cy), subs[(size_t)sb].w * 0.5f, subs[(size_t)sb].h * 0.5f, 1.f, 1.f, mrColor(ox, oy)); n++;
			}
		}
	}
	for (const Ent &e : ents) { // DreamMirror (CS02_Mirror) / ResortMirror (CS03): the shard MirrorSurfaces, visible once the glass is broken
		if (e.removed || (e.type != E_MIRROR && e.type != E_RESORTMIRROR)) continue;
		bool on = false; float w = 54.f, h = 29.f;
		if (e.type == E_MIRROR) { MirrorData *md = mirrorOf(e); on = md && md->smashEnded; }
		else { RMirror *rm = rmOf(e); on = rm && rm->shardReflection; w = RM_W; h = RM_H; }
		if (!on || !mrOverlapsView((float)e.x - 32.f, (float)e.y - 40.f, 64.f, 48.f, cx, cy)) continue;
		uint32_t s = ((uint32_t)e.x * 73856093u) ^ ((uint32_t)e.y * 19349663u) ^ 0x2545F491u;
		for (int k = 0; k < 6; k++) { // ReflectionOffset = (9 + Range(-4, 4), 4 + Range(-2, 2)) per mask
			float ox = 9.f + mrRange(s, -4, 4), oy = 4.f + mrRange(s, -2, 2);
			char nm[56]; snprintf(nm, sizeof nm, "objects/mirror/mirrormask%02d", k); int sb = findSub(nm); if (sb < 0) break;
			const Sub &u = subs[(size_t)sb]; float px = floorf((float)e.x - cx), py = floorf((float)e.y - cy);
			if (e.type == E_MIRROR) mrEmitSub(sb, px, py, u.w * 0.5f, (float)u.h, 1.f, 1.f, mrColor(ox, oy)); // shard.DrawJustified(Position, (0.5, 1), ReflectionColor)
			else { // shard.GetSubtexture((glassbg.W - w) / 2, glassbg.H - h, w, h).DrawJustified(Position, (0.5, 1), ...): the mask cut to the glass window
				uint32_t col = mrColor(ox, oy); float wx0 = px - w * 0.5f, wy0 = py - h, dx = px - w * 0.5f - ((float)u.w - w) * 0.5f, dy = py - h - ((float)u.h - h), ww = w, wh = h;
				mrEmit(wx0, wy0, ww, wh, col, [=]() { clipSet(wx0, wy0, wx0 + ww, wy0 + wh); drawSub(sb, dx, dy, 0.f, 0.f, 1.f, 1.f, col); clipOff(); });
			}
			n++;
		}
	}
	for (const Room &rm : map.rooms) {
		if (!(rm.right() > cx && rm.left() < cx + VIEW_W && rm.bottom() > cy && rm.top() < cy + VIEW_H)) continue;
		for (int layer = 0; layer < 2; layer++) for (const Decal &dc : layer == 0 ? rm.bgDecals : rm.fgDecals) {
			if (dc.fx < 0 || dc.hide) continue;
			DecalFx &f = decalFxs[(size_t)dc.fx]; if (f.kind != 6) continue;
			if (f.mox.size() != f.frames.size()) mirrorDecalOffsets(f, dc.x, dc.y);
			float sy = f.p[1] != 0.f ? 1.f : dc.sy; // MakeMirror shards: scale.Y = 1
			for (size_t i = 0; i < f.frames.size(); i++) {
				const Sub &u = subs[(size_t)f.frames[i]];
				if (!mrOverlapsView(dc.x - u.w * 0.5f * fabsf(dc.sx), dc.y - u.h * 0.5f * fabsf(sy), u.w * fabsf(dc.sx), u.h * fabsf(sy), cx, cy)) continue;
				mrEmitSub(f.frames[i], floorf(dc.x - cx), floorf(dc.y - cy), u.w * 0.5f, u.h * 0.5f, dc.sx, sy, mrColor(f.mox[i], f.moy[i])); n++; // mask.DrawCentered(Position, ReflectionColor, scale)
			}
		}
	}
	return n;
}
static bool mrReflects(const Ent &e) { int t = e.type; if ((t == E_ROTSPIN || t == E_TRACKSPIN) && !spinnerIsDust(e)) return true; /* BladeRotateSpinner / BladeTrackSpinner */ return t == E_REFILL || t == E_BOOSTER || t == E_KEY || t == E_TALKNPC || t == E_SEEKER || t == E_THEO || t == E_HEART || t == E_PLAYERSEEKER || t == E_BERRY || t == E_GOLDBERRY; }
// every MirrorReflection entity's Render(), back to front (the same order as game_render_inner); lights / bloom points are not registered meanwhile (mrSuppress, game.cpp)
static void mirrorSourcesDraw(float cx, float cy) {
	mrSuppress = true; drawCullPad = MR_PAD + 8; // the 384 x 244 target shows 32 px more than the view on every side
	for (const Ent &e : ents) if (mrReflects(e)) drawEntity(e, cx, cy, false);
	berriesRender(cx, cy);
	trailRender(cx, cy, false);
	actorsRender(cx, cy, false, true);
	player.render(cx, cy);
	trailRender(cx, cy, true);
	actorsRender(cx, cy, true, true);
	for (const Ent &e : ents) if (mrReflects(e)) drawEntity(e, cx, cy, true);
	particlesRender(PS_FG, cx, cy); // Level.ParticlesFG
	mrSuppress = false; drawCullPad = 0;
}
static bool mirrorWanted() { return fxPassOn(FXP_MIRROR) && !mrFailed; }
std::vector<uint32_t> mrS, mrM; // the output replaces the mask in place (a result pixel only reads its own mask pixel)
// the reflection drawn over the current target (MirrorSurfaces, depth 9490)
static bool mirrorInit() { // the targets, once; false when they cannot be had
	if (mrSrc != -2) return mrSrc >= 0;
	mrSrc = plat_rt_create(MR_W, MR_H); mrMask = plat_rt_create(MR_W, MR_H);
	if (mrSrc < 0 || mrMask < 0) { mirrorFree(); mrFailed = true; game_log("mirror: no render target (out of VRAM)"); return false; }
	plat_rt_unit(mrSrc); plat_rt_unit(mrMask); plat_rt_origin(mrSrc, (float)MR_PAD, (float)MR_PAD); plat_rt_origin(mrMask, (float)MR_PAD, (float)MR_PAD); // 1 texel = 1 game pixel (the default scale would be 384 / 320)
	if (mrGpuOn) { mrU = plat_rt_create(MR_W, MR_H); if (mrU >= 0) { plat_rt_unit(mrU); plat_rt_origin(mrU, (float)MR_PAD, (float)MR_PAD); } else { mrU = -1; game_log("mirror: no scratch target, CPU pass"); } }
	return true;
}
// the result in mrMask (transparent outside the 320 x 180 view area), mrSrc already drawn
static void mirrorGpuPass(float cx, float cy) {
	plat_rt_set(mrMask); plat_rt_clear(0x00000000u);
	mrMode = 1; mirrorMasksDraw(cx, cy); mrMode = 0;
	plat_rt_set(mrMask); plat_rt_mirror_tint(); plat_rt_set(-1);
}
static void mirrorCpuPass(float cx, float cy) {
	plat_rt_set(mrMask); plat_rt_clear(0x00000000u);
	mirrorMasksDraw(cx, cy);
	plat_rt_set(-1);
	size_t np = (size_t)MR_W * MR_H; mrS.resize(np); mrM.resize(np);
	if (!plat_rt_read(mrSrc, mrS.data()) || !plat_rt_read(mrMask, mrM.data())) return;
	for (int y = 0; y < MR_H; y++) for (int x = 0; x < MR_W; x++) { // Mirrors.fx over the 320 x 180 result (mask pixel = result pixel + 32); the padding stays empty
		uint32_t m = mrM[(size_t)y * MR_W + x]; uint32_t ma = m & 255u; mrM[(size_t)y * MR_W + x] = 0u;
		if (!ma || x < MR_PAD || y < MR_PAD || x >= MR_PAD + 320 || y >= MR_PAD + 180) continue;
		int ox = (int)floorf(((float)(m >> 24) / 255.f - 0.5f) * 64.f), oy = (int)floorf(((float)((m >> 16) & 255u) / 255.f - 0.5f) * 64.f);
		int sx = x + ox, sy = y + oy; sx = sx < 0 ? 0 : sx >= MR_W ? MR_W - 1 : sx; sy = sy < 0 ? 0 : sy >= MR_H ? MR_H - 1 : sy;
		uint32_t s = mrS[(size_t)sy * MR_W + sx]; uint32_t sa = s & 255u; if (!sa) continue;
		float k = (float)ma / 255.f, r = (float)(s >> 24) * k * 0.75f, g = (float)((s >> 16) & 255u) * k * 0.75f, b = (float)((s >> 8) & 255u) * k * 1.4f, a = (float)sa * k;
		auto cl = [](float v) { return (uint32_t)(v < 0.f ? 0.f : v > 255.f ? 255.f : v + 0.5f); };
		mrM[(size_t)y * MR_W + x] = (cl(r) << 24) | (cl(g) << 16) | (cl(b) << 8) | cl(a);
	}
	plat_rt_write(mrMask, mrM.data());
}
// the reflection drawn over the current target (MirrorSurfaces, depth 9490)
void mirrorRender(float cx, float cy) {
	if (!mirrorWanted()) { if (mrSrc != -2 && ++mrIdle > 120) mirrorFree(); return; }
	bool any = false;
	for (const Ent &e : ents) if (!e.removed && (e.type == E_TEMPLEMIRROR || e.type == E_PORTAL)) { any = true; break; }
	if (!any) for (const DecalFx &f : decalFxs) if (f.kind == 6) { any = true; break; }
	if (!any) { if (mrSrc != -2 && ++mrIdle > 120) mirrorFree(); return; }
	mrMode = 2; int n = mirrorMasksDraw(cx, cy); mrMode = 0; // count only, before any target exists: a room whose mirrors are all out of view must not make and drop them every frame
	if (n == 0) { if (mrSrc != -2 && ++mrIdle > 120) mirrorFree(); return; }
	mrIdle = 0;
	if (!mirrorInit()) return;
	if (!(mrGpuOn && mrU >= 0) && !plat_rt_read_current()) return; // no GPU pass and no current read-back (3DS): no reflection (not the bare mask)
	plat_rt_set(mrSrc); plat_rt_clear(0x00000000u); mirrorSourcesDraw(cx, cy); plat_rt_set(-1);
	if (mrGpuOn && mrU >= 0) mirrorGpuPass(cx, cy); else mirrorCpuPass(cx, cy);
	plat_rt_blit(mrMask, RT_BLIT_OVER, -(float)MR_PAD, -(float)MR_PAD, (float)MR_W, (float)MR_H, 0.5f); // MirrorSurfaces.Render: White * 0.5 at the floored camera
}
// host dev (MRSELF=1): synthetic surfaces over a random source, the GPU pass against the CPU pass
void mirrorSelfTest() {
	mrGpuOn = true;
	if (!mirrorInit() || mrU < 0) { printf("mirror selftest: no targets\n"); return; }
	uint32_t seed = 12345u; auto rnd = [&]() { seed = seed * 1664525u + 1013904223u; return seed >> 8; };
	plat_rt_set(mrSrc); plat_rt_clear(0x00000000u);
	for (int i = 0; i < 400; i++) { uint32_t c = (rnd() << 8) | (rnd() % 3 == 0 ? 128u + rnd() % 100u : 255u); rect((float)(int)(rnd() % 380) - 32.f, (float)(int)(rnd() % 240) - 32.f, (float)(4 + rnd() % 40), (float)(4 + rnd() % 30), c); }
	plat_rt_set(-1);
	mrTestSurfaces = []() -> int {
		int n = 0; uint32_t s = 777u; auto r = [&]() { s = s * 1664525u + 1013904223u; return (s >> 8) % 1000u; };
		for (int i = 0; i < 12; i++) { // separate rects, offsets in -32..32
			float ox = (float)((int)(r() % 65) - 32), oy = (float)((int)(r() % 65) - 32); uint32_t col = mrColor(ox, oy);
			float rx = (float)(10 + (i % 4) * 75), ry = (float)(8 + (i / 4) * 55), rw = 60.f, rh = 40.f;
			mrEmit(rx, ry, rw, rh, col, [=]() { rect(rx, ry, rw, rh, col); }); n++;
		}
		return n;
	};
	std::vector<uint32_t> A((size_t)MR_W * MR_H), B((size_t)MR_W * MR_H);
	mirrorCpuPass(0.f, 0.f); plat_rt_read(mrMask, A.data());
	mirrorGpuPass(0.f, 0.f); plat_rt_read(mrMask, B.data());
	int maxd = 0; long cnt = 0, big = 0, only_cpu = 0, only_gpu = 0, nz = 0;
	for (size_t i = 0; i < A.size(); i++) {
		if (A[i]) nz++;
		int d = 0; for (int sh = 0; sh < 32; sh += 8) d = std::max(d, abs((int)((A[i] >> sh) & 255u) - (int)((B[i] >> sh) & 255u)));
		if (d) cnt++; if (d > 3) big++; maxd = std::max(maxd, d); if (A[i] && !B[i]) only_cpu++; if (!A[i] && B[i]) only_gpu++;
	}
	printf("mirror selftest: nonzero CPU px %ld | differing px %ld | >3: %ld | max channel diff %d | CPU-only px %ld | GPU-only px %ld\n", nz, cnt, big, maxd, only_cpu, only_gpu);
	mrTestSurfaces = nullptr;
}
