// fakeheart.cpp - the Farewell fake heart: HeartGem with IsFake (map entity blackGem fake = true, lvl_e-08), ported from Celeste/HeartGem.cs (Awake, OnPlayer, Collect, CollectRoutine,
// DoFakeRoutineWithBird, SkipFakeHeartCutscene, FakeRemoveCameraTrigger) plus the classes it uses: AbsorbOrb.cs, FormationBackdrop.cs, Poem.cs (text null: the Farewell area has no poem).
// d.flags (convert.py blackGem): fake | removeCameraTriggers << 1. Ent: counter 0 idle, 11 collected (still drawn until Visible = false), 12 gone.
// Glitch.Value: set by DoFakeRoutineWithBird (0.75 twice, then 0.8), cleared by SkipFakeHeartCutscene.
// Approximations (3DS: no render-target text / pixel shaders):
//  * Poem: the MagicGlow smoke is translated exactly (see fhSmokeRender). The targets are 400 x 225 / 200 x 112: Poem.cs sizes them min(1920, Engine.ViewWidth) x min(1080, Engine.ViewHeight)
//    and half that, and the view here is 400 x 225 (1920 x 1080 targets would also exceed the PICA200's 1024 x 1024 render-target limit). The uv steps stay those of the 1080p view.
//  * AbsorbOrb / VertexLight / BloomPoint of the bird: the orb bloom points are added (bloomAdd), the bird's light is not.
//  * The player's Depth = -2000000 is honoured only for the FormationBackdrop (the player is drawn again over it); Input.Rumble does not exist on the 3DS.
//  * FakeHeart (the separate class FakeHeart.cs, a bouncing collectible) is not used by any shipped map (no "fakeHeart" entity in LostLevels).
#include "game_internal.h"

FakeHeartS fh; int fhRightWall = -1; // fhRightWall: fakeRightWall (InvisibleBarrier at X + 160)
void fhClear() { fh = FakeHeartS(); fhRightWall = -1; }
int fhAddBarrier(float x, float y, float w, float h) { // InvisibleBarrier
	Ent b{}; b.type = b.d.type = E_BARRIER; b.x = b.d.x = (int)x; b.y = b.d.y = (int)y; b.w = b.d.w = (int)w; b.h = b.d.h = (int)h; b.d.nx = b.x; b.d.ny = b.y; b.d.flags = 0;
	b.collidable = false; b.roomIdx = curRoom; b.entIdx = 62000 + (int)ents.size(); loadNewEntity(b); ents.push_back(b); return (int)ents.size() - 1;
}
static void fhRemoveBarrier(int &i) { if (i >= 0 && i < (int)ents.size()) { ents[(size_t)i].removed = true; ents[(size_t)i].collidable = false; } i = -1; }
void fhRemoveCameraTrigger(const Ent &h) { // FakeRemoveCameraTrigger: CollideFirst<CameraTargetTrigger>().LerpStrength = 0
	for (Ent &t : ents) if (t.type == E_CAMTARGETTRIG && !t.removed && overlap(h.x, h.y, h.x, h.y, t.x, t.y, t.x + t.w, t.y + t.h)) { t.removed = true; t.collidable = false; return; }
}

// ---- the heart entity (Awake / Update / OnPlayer / Collect)
void fhHeartUpdate(int i) {
	Ent &e = ents[(size_t)i];
	if (e.counter == 0) {
		if (e.aux != -7) { // Awake (first update): the player is right of the heart, or the flag is set -> removed; else the invisible right wall
			e.aux = -7;
			if ((player.x > e.x && !player.dead) || hasFlag("fake_heart")) { e.visible = false; e.collidable = false; fhRemoveCameraTrigger(e); e.removed = true; return; } // Alarm(0.0001): FakeRemoveCameraTrigger, RemoveSelf
			fhRightWall = fhAddBarrier((float)e.x + 160.f, (float)e.y - 200.f, 8.f, 400.f);
		}
		if (sceneOnInterval(0.1f)) pEmitN(PS_MID, PT_HeartGem_P_FakeShine, 1, (float)e.x, (float)e.y, 8.f, 8.f); // shineParticle P_FakeShine every 0.1 s
	}
}
void fhPlayerCollider(int i, int hl, int ht, int hr, int hb) { // OnPlayer
	Ent &h = ents[(size_t)i]; Player &p = player;
	if (h.counter != 0 || levelFrozen) return;
	if (!overlap(hl, ht, hr, hb, h.x - 8, h.y - 8, h.x + 8, h.y + 8)) return;
	if (p.dashAttacking()) { fhCollect(i); return; }
	static int lastBounce = -100; if (frameCounter - lastBounce >= 6) { Audio::Play("event:/new_content/game/10_farewell/fakeheart_bounce", (float)h.x, (float)h.y); lastBounce = frameCounter; } // bounceSfxDelay = 0.1
	p.pointBounce((float)h.x, (float)h.y);
}

// AbsorbOrb: entities/heartgem.cpp (shared with the ReflectionHeartStatue)
// ---- per-frame state (FrozenUpdate entities: orbs, poem, FormationBackdrop, bird)
static void fhEndCutscene();
void fhUpdate() {
	if (!fh.active) return;
	if (fh.real) { // the crystal heart's own Coroutine; Update: a dead / missing Player ends the cutscene
		if (player.dead) { fhEndCutscene(); return; }
		if (fh.co.h && !fh.co.finished) fh.co.update();
		if (!fh.active) return;
	}
	absorbOrbsUpdate(fh.orbs);
	// FormationBackdrop.Update (RawDeltaTime)
	fh.fFade = approach(fh.fFade, fh.formation ? 1.f : 0.f, RAW_DT * 3.f);
	if (fh.formation) fh.formWas = true;
	if (fh.formWas) { for (BackdropRenderer *r : {&styFg}) for (auto &b : r->backdrops) if (b->name == "snow" || b->name == "windsnow") b->fadeAlphaMultiplier = 1.f - fh.fFade; if (fh.fFade <= 0.f) fh.formWas = false; } // Snow.Alpha / WindSnowFG.Alpha = 1 - fade
	if (fh.poem.on) { // Poem.Update (Engine.DeltaTime)
		FhPoem &p = fh.poem; p.timer += DT;
		for (FhPoem::P &q : p.p) { q.percent += DT / q.duration * p.particleSpeed; if (q.percent > 1.f) p.particleReset(q, 0.f); }
		p.heart.update();
	}
	if (fh.birdOn) { fh.bird.update(RAW_DT); } // bird.Sprite.UseRawDeltaTime = true
}
void fhRenderWorld(float cx, float cy) { // FormationBackdrop (Depth -1999900), the player (-2000000), AbsorbOrbs (-2000000), the bird (-2000100)
	if (!fh.active && fh.fFade <= 0.f) return;
	if (fh.fFade > 0.f) {
		rect(-10, -10, VIEW_W + 20, VIEW_H + 20, 0x00000000u | (uint32_t)(fminf(fh.fFade * fh.fAlpha * 0.85f, 1.f) * 255.f)); // Draw.Rect(Camera - 1, 322 x 182, Black * fade * Alpha * 0.85)
		if (!player.dead) player.render(cx, cy);
	}
	absorbOrbsRender(fh.orbs, cx, cy, "collectables/heartGem/orb");
	if (fh.birdOn) fh.bird.render(fh.birdX, fh.birdY, cx, cy);
}
// ---- Poem.BeforeRender / Render: the poem target, the MagicGlow "smoke" (Effects/MagicGlow.xnb decoded, ps_2_0 + its pre-shader) and GaussianBlur.Blur(smoke, temp, smoke)
// MagicGlow.Render(poem, timer, -1, Matrix.CreateScale(0.5)): alpha 0.5, pixel = (1 / W, 1 / H) * 3, noiseSample (1, 0.5), noiseDistort (1, 1), noiseEase = timer * 0.05, direction = 0 - (-1) = 1.
// Pre-shader (FXLC, decoded): c_i.x = (i + 1) * pixel.y * direction for i = 0..15. Pixel shader, uv = the smoke pixel centre:
//   noise = tex(noiseSampler(LinearWrap), (uv.x * 1, uv.y * 0.5 + noiseEase)); uv' = uv + (noise.gb - 0.5) * pixel * noiseDistort * 2
//   acc = tex(uv') + sum_i w_i * tex(uv' + (0, c_i.x)), w = 0.94, 0.88, ... 0.04 (steps of 0.06 down to 0.10, then 0.04); out = acc * noise.r * alpha (all four channels, clamped by the target).
// W x H = the poem target of the 1080p original (1920 x 1080: the uv steps are resolution independent); the port's poem target is 400 x 225 and the smoke 200 x 112 (the half-size target).
// GFX.MagicGlowNoise: 128 x 128 random RGB (alpha 0), here filled from the port's random stream. The shader runs on the CPU over read-backs (plat_rt_read / plat_rt_write): 17 bilinear taps per smoke pixel.
int fhPoemRt = -2, fhSmokeRt = -2, fhTempRt = -2; static std::vector<uint8_t> fhNoise; static std::vector<uint32_t> fhSrc, fhOut;
static int fhNoiseTex = -2; bool glowGpuOn = true; // the MagicGlow gather on the GPU (plat_rt_glow, shared with breathing.cpp); false = the CPU loop (host: FX_CPU=1)
// GFX.MagicGlowNoise as a repeating texture, for the GPU gather (n = 128 x 128 x RGB)
int magicGlowNoiseTex(const uint8_t *n) {
	std::vector<uint8_t> px(128 * 128 * 4, 255);
	for (int i = 0; i < 128 * 128; i++) for (int c = 0; c < 3; c++) px[(size_t)i * 4 + c] = n[(size_t)i * 3 + c];
	int t = plat_fxtex_create(128, 128, px.data()); if (t >= 0) plat_fxtex_wrap(t);
	return t;
}
static void fhRtFree() { if (fhNoiseTex >= 0) plat_fxtex_free(fhNoiseTex); fhNoiseTex = -2; if (fhPoemRt >= 0) plat_rt_free(fhPoemRt); if (fhSmokeRt >= 0) plat_rt_free(fhSmokeRt); if (fhTempRt >= 0) plat_rt_free(fhTempRt); fhPoemRt = fhSmokeRt = fhTempRt = -2; }
static inline void fhTexel(const std::vector<uint32_t> &t, int w, int h, int x, int y, float c[4]) { x = x < 0 ? 0 : x >= w ? w - 1 : x; y = y < 0 ? 0 : y >= h ? h - 1 : y; uint32_t p = t[(size_t)y * w + x]; c[0] = (float)(p >> 24); c[1] = (float)((p >> 16) & 255); c[2] = (float)((p >> 8) & 255); c[3] = (float)(p & 255); }
static void fhBilinear(const std::vector<uint32_t> &t, int w, int h, float u, float v, float out[4]) { // SamplerState.LinearClamp
	float fx = u * (float)w - 0.5f, fy = v * (float)h - 0.5f; int x0 = (int)floorf(fx), y0 = (int)floorf(fy); float ax = fx - (float)x0, ay = fy - (float)y0, a[4], b[4], c[4], d[4];
	fhTexel(t, w, h, x0, y0, a); fhTexel(t, w, h, x0 + 1, y0, b); fhTexel(t, w, h, x0, y0 + 1, c); fhTexel(t, w, h, x0 + 1, y0 + 1, d);
	for (int k = 0; k < 4; k++) out[k] = (a[k] * (1.f - ax) + b[k] * ax) * (1.f - ay) + (c[k] * (1.f - ax) + d[k] * ax) * ay;
}
static void fhNoiseSample(float u, float v, float out[3]) { // SamplerState.LinearWrap over the 128 x 128 noise
	float fx = u * 128.f - 0.5f, fy = v * 128.f - 0.5f; int x0 = (int)floorf(fx), y0 = (int)floorf(fy); float ax = fx - (float)x0, ay = fy - (float)y0;
	auto at = [&](int x, int y, int k) { x &= 127; y &= 127; return (float)fhNoise[((size_t)y * 128 + x) * 3 + (size_t)k] / 255.f; };
	for (int k = 0; k < 3; k++) out[k] = (at(x0, y0, k) * (1.f - ax) + at(x0 + 1, y0, k) * ax) * (1.f - ay) + (at(x0, y0 + 1, k) * (1.f - ax) + at(x0 + 1, y0 + 1, k) * ax) * ay;
}
static void fhPoemRender() { // the content of Poem.BeforeRender's `poem` target (400 x 225 = the 1920 x 1080 page * HS), premultiplied
	FhPoem &p = fh.poem;
	plat_rt_base(-1); plat_rt_set(fhPoemRt); plat_rt_clear(0x00000000u);
	if (p.snow.sub < 0) p.snow.load("ovr/snow", 254, 254);
	float hx = 960.f + p.offX, hy = 540.f;
	for (const FhPoem::P &q : p.p) { // OVR "snow" streaks flying into the heart (Color * (1 - num); white = Poem.colors[3])
		float num = easeSineIn(q.percent), px = hx + q.dx * (1.f - num) * 1920.f, py = hy + q.dy * (1.f - num) * 1920.f;
		guiDrawXY(p.snow, px, py, p.color, 1.f + num * 2.f, 0.25f * (0.25f + (1.f - num) * 0.75f), atan2f(-q.dy, -q.dx), 1.f - num);
	}
	if (p.heart.sub >= 0) {
		const Sub &u = subs[p.heart.sub]; float sc = 1.f + p.shake * 0.1f;
		float jx = prRange(-1.f, 1.f) * 16.f * p.shake, jy = prRange(-1.f, 1.f) * 16.f * p.shake;
		drawCalls++; plat_alpha = p.heartAlpha; plat_draw_rot(u.page, u.x, u.y, u.w, u.h, (hx + jx) * HS, (hy + jy) * HS, u.w / 2.0f, u.h / 2.0f, sc, sc, 0.f, 0); plat_alpha = 1.f;
	}
	if (!p.text.empty()) { // DrawPoem x5: four Black * TextAlpha copies at (+-2, 0) / (0, +-2), then Color * TextAlpha; the side ornaments 64 px outside the text (text scale 1.5)
		if (p.side.sub < 0) p.side.load("gui/poemside", 0, 0);
		float tw, th; activeMeasure(p.text.c_str(), tw, th); tw *= 1.5f;
		uint32_t ta = (uint32_t)(fminf(fmaxf(p.textAlpha, 0.f), 1.f) * 255.f + 0.5f);
		auto drawPoem = [&](float ox, float oy, uint32_t rgb, bool black) {
			float cx2 = 960.f + p.offX + ox, cy2 = 540.f + oy;
			uint32_t tint = black ? 0x000000FFu : (rgb == 0xFFFFFF00u ? 0u : (rgb | 0xFFu));
			guiDraw(p.side, cx2 - (tw / 2.f + 64.f), cy2, 0.5f, 0.5f, p.textAlpha, 1.f, 0.f, tint);
			activeDraw(p.text.c_str(), cx2, cy2, 0.5f, 0.5f, 1.5f, rgb | ta);
			guiDraw(p.side, cx2 + (tw / 2.f + 64.f), cy2, 0.5f, 0.5f, p.textAlpha, 1.f, 0.f, tint);
		};
		drawPoem(-2.f, 0.f, 0x00000000u, true); drawPoem(2.f, 0.f, 0x00000000u, true); drawPoem(0.f, -2.f, 0x00000000u, true); drawPoem(0.f, 2.f, 0x00000000u, true);
		drawPoem(0.f, 0.f, p.color & 0xFFFFFF00u, false);
	}
	plat_rt_set(-1);
}
static const float fhW[16] = {0.94f, 0.88f, 0.82f, 0.76f, 0.70f, 0.64f, 0.58f, 0.52f, 0.46f, 0.40f, 0.34f, 0.28f, 0.22f, 0.16f, 0.10f, 0.04f};
// GPU gather: the 17 taps as weighted terms (plat_rt_glow). Deviation: the shader also moves each pixel's sample point by its noise (at most 0.6 texel of the poem target, then blurred); left out.
static bool fhSmokeGpu() {
	if (!glowGpuOn) return false;
	if (fhNoiseTex == -2) fhNoiseTex = magicGlowNoiseTex(fhNoise.data());
	if (fhNoiseTex < 0) return false;
	float off[17], w[17]; off[0] = 0.f; w[0] = 0.5f; // alpha 0.5
	for (int i = 0; i < 16; i++) { off[i + 1] = (float)(i + 1) * (3.f / 1080.f); w[i + 1] = fhW[i] * 0.5f; }
	plat_rt_base(-1); plat_rt_set(fhSmokeRt);
	const bool ok = plat_rt_glow(fhPoemRt, fhNoiseTex, fmodf(fh.poem.timer * 0.05f, 1.f), 17, off, w);
	plat_rt_set(-1);
	return ok;
}
static bool fhSmokeCpu() { // the shader on the CPU over a read-back: only where the GPU gather is unavailable and the read-back sees this frame
	FhPoem &p = fh.poem; const int PW = 400, PH = 225, SW = 200, SH = 112;
	if (!plat_rt_read_current()) return false;
	fhSrc.resize((size_t)PW * PH); fhOut.assign((size_t)SW * SH, 0u);
	if (!plat_rt_read(fhPoemRt, fhSrc.data())) return false;
	const float pixX = 3.f / 1920.f, pixY = 3.f / 1080.f, alpha = 0.5f, ease = p.timer * 0.05f;
	const float *W = fhW;
	// Exact skip: the poem target is premultiplied and mostly transparent. An output pixel whose sampling footprint (every texel its 17 bilinear taps can read, with margin) holds only 0x00000000
	// texels computes acc = 0 and so the output 0 (fhOut is cleared above), which the loop would produce anyway. A summed-area table of the non-zero texels answers that in O(1) per pixel.
	static std::vector<int> fhSat; fhSat.assign((size_t)(PW + 1) * (PH + 1), 0);
	for (int y = 0; y < PH; y++) { int row = 0; for (int x = 0; x < PW; x++) { row += fhSrc[(size_t)y * PW + x] != 0u; fhSat[(size_t)(y + 1) * (PW + 1) + (size_t)(x + 1)] = fhSat[(size_t)y * (PW + 1) + (size_t)(x + 1)] + row; } }
	auto boxEmpty = [&](int x0, int y0, int x1, int y1) { // texel rectangle [x0, x1] x [y0, y1], clamped to the target
		x0 = x0 < 0 ? 0 : x0; y0 = y0 < 0 ? 0 : y0; x1 = x1 > PW - 1 ? PW - 1 : x1; y1 = y1 > PH - 1 ? PH - 1 : y1;
		if (x1 < x0 || y1 < y0) return false; // (cannot happen for a clamped footprint; keep the full computation if it does)
		return fhSat[(size_t)(y1 + 1) * (PW + 1) + (size_t)(x1 + 1)] - fhSat[(size_t)y0 * (PW + 1) + (size_t)(x1 + 1)] - fhSat[(size_t)(y1 + 1) * (PW + 1) + (size_t)x0] + fhSat[(size_t)y0 * (PW + 1) + (size_t)x0] == 0;
	};
	for (int y = 0; y < SH; y++) for (int x = 0; x < SW; x++) {
		{ // footprint: u2 within +-pixX of u, v2 within [v - pixY, v + 17 * pixY] (noise offset <= 1 * pixY, taps up to 16 * pixY); two texels of margin on every side
			float uc = ((float)x + 0.5f) / (float)SW, vc = ((float)y + 0.5f) / (float)SH;
			int bx0 = (int)floorf((uc - pixX) * (float)PW - 0.5f) - 2, bx1 = (int)floorf((uc + pixX) * (float)PW - 0.5f) + 3;
			int by0 = (int)floorf((vc - pixY) * (float)PH - 0.5f) - 2, by1 = (int)floorf((vc + 17.f * pixY) * (float)PH - 0.5f) + 3;
			if (boxEmpty(bx0, by0, bx1, by1)) continue;
		}
		float u = ((float)x + 0.5f) / (float)SW, v = ((float)y + 0.5f) / (float)SH, n[3]; fhNoiseSample(u * 1.f, v * 0.5f + ease, n);
		float u2 = u + (n[1] - 0.5f) * pixX * 1.f * 2.f, v2 = v + (n[2] - 0.5f) * pixY * 1.f * 2.f, acc[4], t[4];
		fhBilinear(fhSrc, PW, PH, u2, v2, acc);
		for (int i = 0; i < 16; i++) { fhBilinear(fhSrc, PW, PH, u2, v2 + (float)(i + 1) * pixY * 1.f, t); for (int k = 0; k < 4; k++) acc[k] += W[i] * t[k]; }
		float m = n[0] * alpha; uint32_t o = 0; for (int k = 0; k < 4; k++) { float c = acc[k] * m; c = c < 0.f ? 0.f : c > 255.f ? 255.f : c; o = (o << 8) | (uint32_t)(c + 0.5f); }
		fhOut[(size_t)y * SW + x] = o;
	}
	return plat_rt_write(fhSmokeRt, fhOut.data());
}
static bool fhSmokeRender() { // MagicGlow.Render into the smoke target, then GaussianBlur.Blur(smoke, temp, smoke)
	if (fhNoise.empty()) { fhNoise.resize(128 * 128 * 3); for (uint8_t &b : fhNoise) b = (uint8_t)(prFloat() * 255.f); }
	if (!fhSmokeGpu() && !fhSmokeCpu()) return false;
	plat_rt_base(-1); plat_rt_set(fhTempRt); plat_rt_clear(0x00000000u); plat_rt_blur(fhSmokeRt, true, 1.f);  // GaussianBlur9, horizontal: smoke -> temp
	plat_rt_set(fhSmokeRt); plat_rt_clear(0x00000000u); plat_rt_blur(fhTempRt, false, 1.f);                  // vertical: temp -> smoke
	plat_rt_set(-1);
	return true;
}
// PixelFontSize.AutoNewline(text, width): Regex.Split(text, "(\\s)") keeps every whitespace char as its own token
static std::string fhAutoNewline(const std::string &text, float width) {
	if (text.empty()) return text;
	auto meas = [](const std::string &t) { float w, h; if (t.empty()) return 0.f; activeMeasure(t.c_str(), w, h); return w; };
	std::vector<std::string> tk; std::string cur;
	for (char c : text) { if (isspace((unsigned char)c)) { tk.push_back(cur); cur.clear(); tk.push_back(std::string(1, c)); } else cur += c; }
	tk.push_back(cur);
	std::string out; float num = 0.f;
	for (const std::string &t2 : tk) {
		float x = meas(t2);
		if (x + num > width) { out += '\n'; num = 0.f; if (t2 == " ") continue; }
		if (x > width) {
			int j = 1, n2 = 0;
			for (; j < (int)t2.size(); j++) if (j - n2 > 1 && meas(t2.substr((size_t)n2, (size_t)(j - n2 - 1))) > width) { out += t2.substr((size_t)n2, (size_t)(j - n2 - 1)); out += '\n'; n2 = j - 1; }
			std::string t3 = t2.substr((size_t)n2); out += t3; num += meas(t3);
		} else { num += x; out += t2; }
	}
	return out;
}
void fhHud() { // Poem.Render (HUD): the smoke at 0.3 * Alpha (2x), then the poem target at Alpha
	FhPoem &p = fh.poem; if (!p.on || p.alpha <= 0.f) { if (!p.on && fhPoemRt != -2) fhRtFree(); return; }
	if (fhPoemRt == -2) { fhPoemRt = plat_rt_create(400, 225); fhSmokeRt = plat_rt_create(200, 112); fhTempRt = plat_rt_create(200, 112); plat_rt_unit(fhPoemRt); } // the poem is drawn in page units (HS): texels
	if (fhPoemRt < 0 || fhSmokeRt < 0 || fhTempRt < 0) return;
	fhPoemRender(); const bool smoke = fhSmokeRender();
	plat_ui(true);
	if (smoke) plat_rt_blit(fhSmokeRt, RT_BLIT_OVER, 0.f, 0.f, 400.f, 225.f, 0.3f * p.alpha);
	plat_rt_blit(fhPoemRt, RT_BLIT_OVER, 0.f, 0.f, 400.f, 225.f, p.alpha);
	plat_ui(false);
}

// ---- SkipFakeHeartCutscene (also the end of the routine)
static void fhFinish() {
	if (fh.done) return; fh.done = true;
	timeRate = 1.f; glitchValue = 0.f; glTwT = -1.f; // Engine.TimeRate = 1; Glitch.Value = 0
	if (fh.sfx) { Audio::Stop(fh.sfx); fh.sfx = nullptr; }
	sessFlags.insert("fake_heart"); levelFrozen = false; fh.formation = false;
	Audio::SetMusic("event:/new_content/music/lvl10/intermission_heartgroove");
	Player &p = player;
	if (!p.dead) {
		p.csPlay("idle"); p.setState(StNormal); p.dashes = 1; p.spdX = p.spdY = 0.f; // Active = true, StateMachine.State = 0, Dashes = 1, Speed = 0
		p.moveV(200.f); // entity.MoveV(200)
		for (int k = 0; k < 10; k++) p.updateHair();
	}
	fh.orbs.clear(); fh.poem.on = false; fh.birdOn = false; fhRtFree();
	if (fh.ent >= 0 && fh.ent < (int)ents.size()) fhRemoveCameraTrigger(ents[(size_t)fh.ent]);
	for (int &w : fh.walls) fhRemoveBarrier(w); fh.walls.clear(); fhRemoveBarrier(fhRightWall);
	if (fh.ent >= 0 && fh.ent < (int)ents.size()) { ents[(size_t)fh.ent].removed = true; ents[(size_t)fh.ent].collidable = false; }
	csCamFree = false; fh.active = false;
	fh.fFade = 0.f; for (auto &b : styFg.backdrops) if (b->name == "snow" || b->name == "windsnow") b->fadeAlphaMultiplier = 1.f; // FormationBackdrop.Display = false (the fade-out is snapped)
}
static void fhOnEnd(bool skipped) { if (skipped) fhFinish(); } // Level.StartCutscene(SkipFakeHeartCutscene): only a skip runs it
static Coro fhStepForward() { // PlayerStepForward
	co_await waitSeconds(0.1f);
	if (solidPoint(player.x + 12, player.y + 1)) co_await sub(csPlayerWalkToExact(player.x + 10)); // entity.CollideCheck<Solid>(Position + (12, 1)) -> DummyWalkToExact((int)X + 10)
	co_await waitSeconds(0.2f);
}

static Coro fhBirdRoutine() { // DoFakeRoutineWithBird
	FakeHeartS &f = fh; Player &p = player;
	const float panAmount = 64.f;
	float panFromX = camX, panFromY = camY, panToX = camX - panAmount, panToY = camY;
	float birdFromX = panToX - 16.f, birdFromY = (float)p.y - 20.f, birdToX = panFromX + 320.f + 16.f, birdToY = (float)p.y - 20.f;
	co_await waitSeconds(2.f);
	glitchValue = 0.75f; while (glitchValue > 0.f) { glitchValue = approach(glitchValue, 0.f, RAW_DT * 4.f); levelShake(); co_await waitFrame(); }
	co_await waitSeconds(1.1f);
	glitchValue = 0.75f; while (glitchValue > 0.f) { glitchValue = approach(glitchValue, 0.f, RAW_DT * 4.f); levelShake(); co_await waitFrame(); }
	co_await waitSeconds(0.4f);
	csCamFree = true;
	for (float t = 0.f; t < 1.f; t += RAW_DT / 2.f) { float e = easeCubeInOut(t); camX = panFromX + (panToX - panFromX) * e; camY = panFromY + (panToY - panFromY) * e; f.poem.offX = panAmount * 8.f * e; co_await waitFrame(); }
	if (!f.birdInit) { f.birdInit = true; f.bird.create("bird"); }
	f.bird.play("fly"); f.birdOn = true; f.birdX = birdFromX; f.birdY = birdFromY; f.birdTrail = 0.f; // BirdNPC.Modes.None, Facing Right, Depth -2000100
	for (float t = 0.f; t < 1.f; t += RAW_DT / 2.6f) {
		float e = easeCubeInOut(t); camX = panToX + (panFromX - panToX) * e; camY = panToY + (panFromY - panToY) * e; f.poem.offX = panAmount * 8.f * easeCubeInOut(1.f - t);
		if (t > 0.1f && t <= 0.9f) { float n3 = (t - 0.1f) / 0.8f; f.birdX = birdFromX + (birdToX - birdFromX) * n3; f.birdY = birdFromY + (birdToY - birdFromY) * n3 + sinf(n3 * 8.f) * 8.f; }
		f.birdTrail -= RAW_DT; if (f.birdTrail <= 0.f) { f.birdTrail += 0.2f; trailAdd(f.bird, f.birdX, f.birdY, f.bird.scx, f.bird.scy, 0x639BFFFFu, -1, 1.f, true); } // OnRawInterval(0.2): TrailManager.Add(bird, 639bff, 1, frozenUpdate, useRawDeltaTime)
		co_await waitFrame();
	}
	f.birdOn = false;
	timeRate = 0.f; levelFrozen = false; p.setState(StDummy); p.dummyGravity = false; p.dummyAutoAnimate = false; // level.Frozen = false; player.Active = false; State = 11
	while (timeRate != 1.f) { timeRate = approach(timeRate, 1.f, 0.5f * RAW_DT); co_await waitFrame(); }
	timeRate = 1.f;
	co_await sub(csSay("CH9_FAKE_HEART"));
	if (f.sfx) Audio::SetParameter(f.sfx, "end", 1.f);
	co_await waitSeconds(0.283f);
	f.formation = false; // FormationBackdrop.Display = false
	for (float t = 0.f; t < 1.f; t += RAW_DT / 0.2f) { f.poem.textAlpha = easeCubeIn(1.f - t); f.poem.particleSpeed = f.poem.textAlpha; co_await waitFrame(); }
	f.poem.heart.play("break", true); f.poem.broke = true; // poem.Heart.Play("break"): frames 11-32 at 0.07, then the animation ends
	while (f.poem.heart.animating) { f.poem.shake += DT; co_await waitFrame(); }
	f.poem.on = false;
	for (int k = 0; k < 10; k++) absorbOrbAdd(fh.orbs, camX + 160.f, camY + 90.f, true, camX + 160.f, camY - 64.f); // new AbsorbOrb(Camera + (160, 90), null, Camera + (160, -64))
	levelShake();
	glitchValue = 0.8f; while (glitchValue > 0.f) { glitchValue -= DT * 4.f; co_await waitFrame(); }
	glitchValue = fmaxf(glitchValue, 0.f);
	co_await waitSeconds(0.25f);
	Audio::SetMusic("event:/new_content/music/lvl10/intermission_heartgroove");
	p.dummyGravity = true; p.dummyAutoAnimate = true; p.setState(StDummy);
	while (!p.onGround && (float)p.bottom() < (float)map.rooms[(size_t)curRoom].bottom()) co_await waitFrame(); // while (!player.OnGround() && player.Bottom < Level.Bounds.Bottom)
	p.facing = 1;
	co_await waitSeconds(0.5f);
	{ std::vector<std::function<Coro()>> ev; ev.push_back(fhStepForward); co_await sub(csSay("CH9_KEEP_GOING", ev)); }
	fhFinish(); // SkipFakeHeartCutscene(level); level.EndCutscene()
}
static void fhEndCutscene(); // HeartGem.EndCutscene
static void fhRegisterAsCollected() { // HeartGem.RegisterAsCollected (Achievements: none on the 3DS)
	int um = unlockedModes();
	sess.heart = true; sessUpdateLevelStartDashes(); // Session.HeartGem, UpdateLevelStartDashes
	areaSave().heart = 1; registerPoemEntryForMap(); // SaveData.RegisterHeartGem(area), RegisterPoemEntry(poemID)
	if (um < 3 && unlockedModes() >= 3) sess.unlockedCSide = true;
	profileSave();
}
static Coro fhRoutine(int hi) { // CollectRoutine (IsFake and the crystal hearts)
	FakeHeartS &f = fh; Player &p = player; bool fake = !f.real;
	const int mode = f.mode; const bool completeArea = f.completeArea;
	if (fake) {} else levelCanRetry = false; // level.CanRetry = false (fake: level.StartCutscene)
	if (completeArea || fake) { Audio::SetMusic(nullptr); Audio::SetAmbience(nullptr); }
	if (completeArea) levelRegisterAreaComplete(); // the following Strawberries: OnCollect
	f.sfx = Audio::Play(fake ? "event:/new_content/game/10_farewell/fakeheart_get" : mode == 1 ? "event:/game/general/crystalheart_red_get" : mode == 2 ? "event:/game/general/crystalheart_gold_get" : "event:/game/general/crystalheart_blue_get", f.x, f.y); // SoundEmitter.Play(text, this)
	{ const Room &rm = map.rooms[(size_t)curRoom]; // three InvisibleBarriers around the room bounds
		f.walls.push_back(fhAddBarrier((float)rm.right(), (float)rm.top(), 8.f, (float)(rm.bottom() - rm.top())));
		f.walls.push_back(fhAddBarrier((float)(rm.left() - 8), (float)rm.top(), 8.f, (float)(rm.bottom() - rm.top())));
		f.walls.push_back(fhAddBarrier((float)rm.left(), (float)(rm.top() - 8), (float)(rm.right() - rm.left()), 8.f)); }
	co_await waitFrame(); // Add(white = heartGemWhite); Depth = -2000000
	celesteFreeze(0.2f);
	co_await waitFrame();
	timeRate = 0.5f; // player.Depth = -2000000
	for (int k = 0; k < 10; k++) absorbOrbAdd(fh.orbs, f.x, f.y, false, 0.f, 0.f);
	levelShake(); csFlash(0xFFFFFFFF);
	f.formation = true; f.fAlpha = 1.f; // FormationBackdrop.Display = true, Alpha = 1
	if (hi >= 0 && hi < (int)ents.size()) { ents[(size_t)hi].visible = false; ents[(size_t)hi].counter = 12; } // light.Alpha = bloom.Alpha = 0; Visible = false
	for (float t = 0.f; t < 2.f; t += RAW_DT) { timeRate = approach(timeRate, 0.f, RAW_DT * 0.25f); co_await waitFrame(); }
	co_await waitFrame();
	if (p.dead) co_await waitSeconds(100.f); // yield return 100f (the Update's EndCutscene ends it first)
	timeRate = 1.f; levelFrozen = true; // Tag = FrozenUpdate; level.Frozen = true
	if (!fake) {
		fhRegisterAsCollected();
		if (completeArea) { lvTimerStopped = true; levelRegisterCompletion(); } // level.TimerStopped = true; level.RegisterAreaComplete()
	}
	f.poem = FhPoem(); f.poem.on = true; f.poem.alpha = 0.f; // new Poem(text, IsFake ? 3 : Mode, Mode == CSide || IsFake ? 1 : 0.6)
	f.poem.mode = fake ? 3 : mode;
	{ static const uint32_t cols[4] = {0x8CC7FAFFu, 0xFF668AFFu, 0xFFFC24FFu, 0xFFFFFFFFu}; f.poem.color = cols[f.poem.mode]; }
	f.poem.heartAlpha = (mode == 2 || fake) ? 1.f : 0.6f;
	if (!fake) { // Dialog.Clean("poem_" + PoemID): A and B sides of chapters 1-7 and the Core
		int c = chapterOfMap(mapIndex), pm = -1; for (int s2 = 0; s2 < 2; s2++) if (chapters[c].side[s2] == mapIndex) pm = s2;
		if (pm >= 0 && c >= 1 && c <= 9 && c != 8) {
			int id = (c - 1 - (c == 9 ? 1 : 0)) * 2 + pm; std::string key = std::string("poem_") + poemIds[id], txt = dialogClean(key.c_str());
			for (size_t q; (q = txt.find("{n}")) != std::string::npos;) txt.replace(q, 3, "\n"); // Language: {n} -> newline
			f.poem.text = fhAutoNewline(txt, 1024.f);
		}
	}
	for (size_t k = 0; k < 80; k++) f.poem.particleReset(f.poem.p[k], prFloat());
	{ char pre[16]; snprintf(pre, sizeof pre, "hg/%d/", f.poem.mode); f.poem.heart.prefix = pre; }
	f.poem.heart.addLoop("idle", "spin", 0.08f, {0});
	if (fake) {
		f.poem.heart.addLoop("spin", "spin", 0.08f, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10});
		f.poem.heart.add("break", "spin", 0.07f, "", {11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32});
	} else f.poem.heart.addLoop("spin", "spin", 0.08f, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10});
	f.poem.heart.play("spin");
	for (float t = 0.f; t < 1.f; t += RAW_DT) { f.poem.alpha = easeCubeOut(t); co_await waitFrame(); }
	f.poem.alpha = 1.f;
	if (fake) { co_await sub(fhBirdRoutine()); co_return; }
	while (!csMenuIn.confirm && !csMenuIn.cancel) co_await waitFrame(); // Input.MenuConfirm / MenuCancel .Pressed
	if (f.sfx) Audio::SetParameter(f.sfx, "end", 1.f);
	if (!completeArea) {
		f.formation = false; // FormationBackdrop.Display = false
		for (float t = 0.f; t < 1.f; t += RAW_DT * 2.f) { f.poem.alpha = easeCubeIn(1.f - t); co_await waitFrame(); }
		fhEndCutscene();
	} else {
		LvlWipePtr fw = lvlWipeNew(false); fw->Duration = 3.25f; // FadeWipe(level, wipeIn: false) { Duration = 3.25 }
		co_await sub(lvlWipeWait(fw)); // yield return fadeWipe.Duration
		completeNoSpotlight = true; completeSkipScreen = false; levelComplete(); // level.CompleteArea(spotlightWipe: false, skipScreenWipe: true)
	}
}
static void fhEndCutscene() { // HeartGem.EndCutscene
	levelFrozen = false; levelCanRetry = true; fh.formation = false; timeRate = 1.f;
	fh.poem.on = false; fhRtFree();
	for (int &w : fh.walls) fhRemoveBarrier(w); fh.walls.clear();
	if (fh.ent >= 0 && fh.ent < (int)ents.size()) { ents[(size_t)fh.ent].removed = true; ents[(size_t)fh.ent].collidable = false; ents[(size_t)fh.ent].counter = 12; }
	fh.orbs.clear(); fh.active = false; fh.fFade = 0.f;
	for (auto &b : styFg.backdrops) if (b->name == "snow" || b->name == "windsnow") b->fadeAlphaMultiplier = 1.f;
	fh.sfx = nullptr;
}
void fhCollect(int i) { // Collect: the heart's Coroutine (UseRawDeltaTime); IsFake also starts the level cutscene
	Ent &h = ents[(size_t)i];
	bool real = !(h.d.flags & 1);
	h.counter = 11; fh = FakeHeartS(); fh.active = true; fh.x = (float)h.x; fh.y = (float)h.y; fh.ent = i; fh.birdTrail = 0.f; fh.real = real; fh.collected = true;
	if (real) { // area mode / complete flag
		int c = chapterOfMap(mapIndex); fh.mode = 0; for (int s2 = 0; s2 < 3; s2++) if (chapters[c].side[s2] == mapIndex) fh.mode = s2;
		fh.completeArea = fh.mode != 0 || areaOfMap(mapIndex) == 9; // !IsFake && (Mode != Normal || ID == 9)
	}
	for (const Ent &t : ents) if (t.type == E_ANGRYOSHIRO && !t.removed) oshCanTime = false; // Tracker.GetEntity<AngryOshiro>()?.StopControllingTime()
	if (h.d.flags & 2) for (Ent &t : ents) if (t.type == E_CAMOFFTRIG && !t.removed) t.removed = true; // removeCameraTriggers: CameraOffsetTrigger.RemoveSelf
	if (real) { fh.co.start(fhRoutine(i)); if (fh.co.h) fh.co.h.promise().useRawDT = true; game_log("heart collected"); return; }
	csStart("FakeHeart", fhRoutine(i), fhOnEnd);
	if (csCo.h) csCo.h.promise().useRawDT = true;
	game_log("fake heart collected");
}
void fhFrozenTick() { if (fh.active) { csStep(); fhUpdate(); } } // Level.Frozen: only FrozenUpdate entities run (the heart's Coroutine, orbs, poem, formation, bird)
