// styleground_fx.h - declarations from render/styleground_fx.cpp that other modules use.
#pragma once

float styMod(float x, float m);
void styPixel(float x, float y, uint32_t rgb00, int a);
void styTris(const PVtx *v, int n);
PVtx styVtx(float x, float y, float r, float g, float b, float a);
float styLerpAngleApproach(float val, float target, float maxMove);
struct StarsBG : Backdrop {
	struct Star { float x, y, timer, rate; int set; };
	Star stars[100]; int sub[3][4]; float falling = 0.f;
	StarsBG() {
		for (int s = 0; s < 3; s++) for (int i = 0; i < 4; i++) { char n[48]; snprintf(n, sizeof n, "bgs/02/stars/%c%02d", 'a' + s, i); sub[s][i] = findSub(n); }
		for (Star &st : stars) { st.x = decoRandFM(320.f); st.y = decoRandFM(180.f); st.timer = decoRandFM((float)M_PI * 2.f); st.rate = 2.f + decoRandFM(2.f); st.set = decoRandI(3); }
	}
	void update() override {
		Backdrop::update();
		if (visible) {
			for (Star &s : stars) s.timer += DT * s.rate;
			if (sessDreaming) falling += DT * 12.f;
		}
	}
	// The dream trail of a star frame is the same 9 flat-teal copies every time, so the 12 frames (3 sets x 4) are baked once into a render target
	// (alpha-over onto transparent, premultiplied) and each star is one quad: the stacked result is identical to the 9 separate draws.
	static constexpr int TRAIL = 7;
	static int &bakeRt() { static int rt = -2; return rt; }
	int bakeSub[12] = {-9, -9, -9, -9, -9, -9, -9, -9, -9, -9, -9, -9}; int cellW = 0, cellH = 0;
	bool bake() {
		int &rt = bakeRt(); bool same = rt >= 0;
		for (int s = 0; s < 3; s++) for (int i = 0; i < 4; i++) if (bakeSub[s * 4 + i] != sub[s][i]) same = false;
		if (same) return true;
		cellW = 0; cellH = 0;
		for (int s = 0; s < 3; s++) for (int i = 0; i < 4; i++) { int sb = sub[s][i]; if (sb < 0) return false; cellW = std::max(cellW, (int)subs[sb].w); cellH = std::max(cellH, (int)subs[sb].h); }
		cellW = std::max(cellW, 1); cellH += TRAIL;
		if (cellW * 12 > 320) return false;
		if (rt < 0) { rt = plat_rt_create(320, cellH); plat_rt_point(rt); } // pixel art: the quads must take the same texels as the nine direct draws
		if (rt < 0) return false;
		bool wasClip = clipOn; clipOff();
		plat_rt_set(rt); plat_rt_clear(0x00000000);
		for (int s = 0; s < 3; s++) for (int i = 0; i < 4; i++) {
			int sb = sub[s][i], ox = (s * 4 + i) * cellW;
			for (int j = 0; j < 8; j++) { int a = (int)(255.f * 0.7f * (1.f - (float)j / 8.f)); drawSub(sb, (float)ox, (float)(TRAIL - j), 0.f, 0.f, 1.f, 1.f, 0x00808000u | (uint32_t)a); }
			drawSub(sb, (float)ox, (float)TRAIL, 0.f, 0.f, 1.f, 1.f, 0x00808000u | (uint32_t)(255.f * 0.7f));
		}
		plat_rt_set(-1); if (wasClip) clipOn = true;
		for (int s = 0; s < 3; s++) for (int i = 0; i < 4; i++) bakeSub[s * 4 + i] = sub[s][i];
		return true;
	}
	bool coversView() const override { return true; } // its first draw is an opaque black 320x180 rect
	void render(float cx, float cy) override {
		(void)cx;
		rect(0.f, 0.f, 320.f, 180.f, 0x000000FF);
		int num = 100; bool dream = sessDreaming;
		if (!dream) num /= 2;
#ifdef NO_STAR_CACHE
		bool baked = false; // -DNO_STAR_CACHE: the nine copies per star
#else
		// On the 3DS too (2026-11-26): not verified on a console. The tile chunk cache, which uses render targets the same way, stays off there (build 177, garbled terrain on a New 2DS XL).
		bool baked = dream && !clipOn && bake(); // a clipped draw (mirror reflections) keeps the per-copy path
#endif
		if (baked) plat_rt_draw_sub_begin();
		for (int i = 0; i < num; i++) {
			const Star &s = stars[i];
			int cnt = 4, k = (int)((sin((double)s.timer) + 1.0) / 2.0 * (double)cnt); k %= cnt;
			int sb = sub[s.set][k]; if (sb < 0) continue;
			float px = s.x, py = s.y;
			if (dream) {
				py -= cy; py += falling * s.rate; py = fmodf(py, 180.f); if (py < 0.f) py += 180.f;
				if (baked) { drawCalls++; plat_rt_draw_sub(bakeRt(), (s.set * 4 + k) * cellW, 0, cellW, cellH, ceilf(px - 7.5f - 0.5f), ceilf(py - 7.5f - 0.5f) - (float)TRAIL); continue; }
				for (int j = 0; j < 8; j++) { // the trail: Teal * 0.7 * (1 - j / 8) at position - UnitY * j (a flat Teal tint: the stars are not modulated)
					int a = (int)(255.f * 0.7f * (1.f - (float)j / 8.f));
					drawSub(sb, ceilf(px - 7.5f - 0.5f), ceilf(py - (float)j - 7.5f - 0.5f), 0.f, 0.f, 1.f, 1.f, 0x00808000u | (uint32_t)a);
				}
				drawSub(sb, ceilf(px - 7.5f - 0.5f), ceilf(py - 7.5f - 0.5f), 0.f, 0.f, 1.f, 1.f, 0x00808000u | (uint32_t)(255.f * 0.7f));
			} else drawSub(sb, ceilf(px - 7.5f - 0.5f), ceilf(py - 7.5f - 0.5f), 0.f, 0.f);
		}
		if (baked) plat_rt_draw_sub_end();
	}
};
struct Godrays : Backdrop {
	struct Ray { float x, y, percent, duration, width, length; void reset() { percent = 0.f; x = decoRandFM(384.f); y = decoRandFM(244.f); duration = 4.f + decoRandF() * 8.f; width = (float)(8 + decoRandI(8)); length = (float)(20 + decoRandI(20)); } };
	PVtx vertices[36]; int vertexCount = 0; Ray rays[6]; float fade = 0.f;
	Godrays() { useSpritebatch = false; for (Ray &r : rays) { r.reset(); r.percent = decoRandF(); } }
	void update() override {
		fade = approach(fade, isVisible() ? 1.f : 0.f, DT);
		visible = fade > 0.f;
		if (!visible) return;
		float vx = cosf(-1.6707964f), vy = sinf(-1.6707964f), v2x = -vy, v2y = vx; // AngleToVector(-1.6707964)
		int num = 0;
		for (Ray &r : rays) {
			if (r.percent >= 1.f) r.reset();
			r.percent += DT / r.duration; r.y += 8.f * DT;
			float percent = r.percent;
			float n2 = -32.f + styMod(r.x - camX * 0.9f, 384.f), n3 = -32.f + styMod(r.y - camY * 0.9f, 244.f);
			float x = (float)(int)n2, y = (float)(int)n3;
			float t = fminf(fmaxf(((percent < 0.5f) ? percent : (1.f - percent)) * 2.f, 0.f), 1.f);
			float k = easeCubeInOut(t) * fade;
			if (!player.dead) {
				float dx = x + camX - (float)player.x, dy = y + camY - (float)player.y, d = sqrtf(dx * dx + dy * dy);
				if (d < 64.f) k *= 0.25f + 0.75f * (d / 64.f);
			}
			float cr = (float)0xf5 / 255.f * 0.5f * k, cg = (float)0x2b / 255.f * 0.5f * k, cb = (float)0x63 / 255.f * 0.5f * k, ca = 0.5f * k; // f52b63 * 0.5 * ...
			PVtx a = styVtx(x + v2x * r.width + vx * r.length, y + v2y * r.width + vy * r.length, cr, cg, cb, ca), b = styVtx(x - v2x * r.width, y - v2y * r.width, cr, cg, cb, ca);
			PVtx c = styVtx(x + v2x * r.width, y + v2y * r.width, cr, cg, cb, ca), d2 = styVtx(x - v2x * r.width - vx * r.length, y - v2y * r.width - vy * r.length, cr, cg, cb, ca);
			vertices[num++] = a; vertices[num++] = b; vertices[num++] = c; vertices[num++] = b; vertices[num++] = c; vertices[num++] = d2;
		}
		vertexCount = num;
	}
	void render(float, float) override { if (vertexCount > 0 && fade > 0.f) styTris(vertices, vertexCount); }
};
struct PixelField : Backdrop {
	struct Particle { float x, y, percent, duration, dx, dy, speed, spin; int color; };
	Particle particles[50]; float fade = 0.f;
	int colorCount = 1; uint32_t colors[2] = {0, 0};
	float speedMin = 4.f, speedMax = 14.f; bool intSpeed = true;
	void reset(int i, float p) {
		Particle &t = particles[i];
		t.percent = p; t.x = (float)decoRandI(320); t.y = (float)decoRandI(180);
		t.speed = intSpeed ? (float)((int)speedMin + decoRandI((int)speedMax - (int)speedMin)) : decoRandRange(speedMin, speedMax);
		t.spin = decoRandRange(0.25f, (float)M_PI * 6.f); t.duration = decoRandRange(1.f, 4.f);
		float an = decoRandFM((float)M_PI * 2.f); t.dx = cosf(an); t.dy = sinf(an);
		t.color = decoRandI(colorCount);
	}
	void init() { for (int i = 0; i < 50; i++) reset(i, decoRandF()); }
	void stepParticles(float moveScale = 1.f, float extraY = 0.f) {
		for (int i = 0; i < 50; i++) {
			if (particles[i].percent >= 1.f) reset(i, 0.f);
			particles[i].percent += DT / particles[i].duration;
			particles[i].x += particles[i].dx * particles[i].speed * moveScale * DT; particles[i].y += particles[i].dy * particles[i].speed * moveScale * DT;
			particles[i].y += extraY * DT;
		}
	}
	void drawParticles(float cx, float cy, float fadeNow, const uint32_t *cols) {
		for (int i = 0; i < 50; i++) {
			float px = styMod(particles[i].x - cx, 320.f), py = styMod(particles[i].y - cy, 180.f);
			float percent = particles[i].percent;
			float num = percent < 0.7f ? styClampedMap(percent, 0.f, 0.3f) : styClampedMap(percent, 0.7f, 1.f, 1.f, 0.f);
			styPixel(px, py, cols[particles[i].color] & 0xFFFFFF00u, (int)(255.f * fadeNow * num));
		}
	}
};
struct MirrorFG : PixelField {
	MirrorFG() { colorCount = 1; colors[0] = 0xFF000000u; init(); } // Color.Red
	void update() override { Backdrop::update(); stepParticles(); fade = approach(fade, visible ? 1.f : 0.f, DT); }
	void render(float cx, float cy) override { if (!(fade <= 0.f)) drawParticles(cx, cy, fade, colors); }
};
struct ReflectionFG : PixelField {
	ReflectionFG() { colorCount = 1; colors[0] = 0xF52B6300u; init(); }
	void update() override { Backdrop::update(); stepParticles(); fade = approach(fade, visible ? 1.f : 0.f, DT); }
	void render(float cx, float cy) override { if (!(fade <= 0.f)) drawParticles(cx, cy, fade, colors); }
};
struct CoreStarsFG : PixelField {
	CoreStarsFG() { colorCount = 2; colors[0] = 0xFFFFFF00u; colors[1] = 0xD8BAF800u; speedMin = 2.f; speedMax = 5.f; intSpeed = false; init(); } // Calc.Random.Range(2f, 5f)
	void update() override { Backdrop::update(); stepParticles(); fade = approach(fade, visible ? 1.f : 0.f, DT); }
	void render(float cx, float cy) override { if (!(fade <= 0.f)) drawParticles(cx, cy, fade, colors); }
};
void levelNextColorGrade(const char *next, float speed);
void levelSnapColorGrade(const char *next);
extern float distortWaterAlpha , distortWaterSineDir;
struct HeatWave : PixelField {
	uint32_t currentColors[2] = {0, 0}; float colorLerpV = 1.f, heat = 0.f; bool show = false, wasShow = false;
	Parallax *mist1 = nullptr, *mist2 = nullptr;
	static constexpr uint32_t hot[2] = {0xFF000000u, 0xFFA50000u}, cold[2] = {0x87CEFA00u, 0x00808000u}; // Red, Orange / LightSkyBlue, Teal
	HeatWave() {
		colorCount = 2; init(); colorLerpV = 1.f;
		mist1 = new Parallax; mist2 = new Parallax; // new Parallax(GFX.Misc["mist"])
		mist1->sub = mist2->sub = findSub("mist");
	}
	~HeatWave() { delete mist1; delete mist2; }
	void update() override {
		show = isVisible() && coreMode != 0; // level.CoreMode != None
		if (show) {
			if (!wasShow) { colorLerpV = coreMode == 1 ? 1.f : 0.f; levelNextColorGrade(coreMode == 1 ? "hot" : "cold", 1.f); }
			else levelSnapColorGrade(coreMode == 1 ? "hot" : "cold");
			colorLerpV = approach(colorLerpV, coreMode == 1 ? 1.f : 0.f, DT * 100.f);
			for (int i = 0; i < 2; i++) currentColors[i] = colorLerp(cold[i] | 0xFF, hot[i] | 0xFF, colorLerpV) & 0xFFFFFF00u;
		}
		else levelNextColorGrade("none", 1.f);
		stepParticles(coreMode == 2 ? 0.25f : 1.f, coreMode == 1 ? -10.f : 0.f);
		fade = approach(fade, show ? 1.f : 0.f, DT);
		heat = approach(heat, (show && coreMode == 1) ? 1.f : 0.f, DT * 100.f);
		auto lerpHex = [](uint32_t a, uint32_t b, float t) { return colorLerp(a | 0xFF, b | 0xFF, t) & 0xFFFFFF00u; };
		mist1->tintRGB = lerpHex(0x639bff00u, 0xf1b22b00u, heat); mist1->colorA = (int)(255.f * fade * 0.7f);
		mist2->tintRGB = lerpHex(0x5fcde400u, 0xf12b3a00u, heat); mist2->colorA = (int)(255.f * fade * 0.7f);
		mist1->speedX = 4.f * heat; mist1->speedY = -20.f * heat; mist2->speedX = 4.f * heat; mist2->speedY = -40.f * heat;
		mist1->update(); mist2->update();
		if (heat > 0.f) { distortWaterSineDir = -1.f; distortWaterAlpha = heat * 0.5f; } else distortWaterAlpha = 1.f; // Distort.WaterSineDirection / WaterAlpha
		wasShow = show;
	}
	void render(float cx, float cy) override {
		if (fade <= 0.f) return;
		drawParticles(cx, cy, fade, currentColors);
		mist1->render(cx, cy); mist2->render(cx, cy);
	}
};
bool heatWaveDisplacing();
struct Petals : Backdrop {
	struct Particle { float x, y, speed, spin, maxRotate, rotCounter; };
	Particle p[40]; float fade = 0.f; int sub = -1;
	Petals() {
		sub = findSub("particles/petal");
		for (Particle &t : p) {
			t.x = (float)decoRandI(352); t.y = (float)decoRandI(212); t.speed = decoRandRange(6.f, 16.f); t.spin = decoRandRange(8.f, 12.f) * 0.2f;
			decoRandI(1); // Color
			t.rotCounter = decoRandF() * ((float)M_PI * 2.f); t.maxRotate = decoRandRange(0.3f, 0.6f) * ((float)M_PI / 2.f);
		}
	}
	void update() override { Backdrop::update(); for (Particle &t : p) { t.y += t.speed * DT; t.rotCounter += t.spin * DT; } fade = approach(fade, visible ? 1.f : 0.f, DT); }
	void render(float cx, float cy) override {
		if (fade <= 0.f || sub < 0) return;
		const Sub &u = subs[sub]; uint32_t tint = 0xFF3AA300u | (uint32_t)(255.f * fade);
		for (const Particle &t : p) {
			float x = -16.f + styMod(t.x - cx, 352.f), y = -16.f + styMod(t.y - cy, 212.f);
			float num = (float)(1.5707963705062866 + sin((double)(t.rotCounter * t.maxRotate)) * 1.0);
			x += cosf(num) * 4.f; y += sinf(num) * 4.f;
			drawSubRot(sub, x, y, u.w * 0.5f, u.h * 0.5f, 1.f, 1.f, num - 0.8f, tint); // DrawCentered(position, colour * fade, 1, rotation)
		}
	}
};
void northernLightsBlur(int rt); // styleground_fx.cpp (CPU fallback)
bool northernLightsBlurGpu(int src, int dst); // styleground_fx.cpp: the same pass on the GPU, src -> dst (both 320x180); false when it cannot
struct NorthernLights : Backdrop {
	struct Node { float x, y, texOff, height, topAlpha, bottomAlpha, sineOffset; uint32_t color; };
	struct Strand {
		std::vector<Node> nodes; float duration = 0, percent = 0, alpha = 0;
		void reset(float startPercent);
	};
	static uint32_t pick() { static const uint32_t cols[4] = {0x2de07900u, 0x62f4f600u, 0x45bc2e00u, 0x3856f000u}; return cols[decoRandI(4)]; }
	std::vector<Strand> strands; float px[50], py[50], pspeed[50]; uint32_t pcolor[50]; float timer = 0.f;
	float offsetY = 0.f, alphaMul = 1.f; // OffsetY, NorthernLightsAlpha
	int texSub = -1;
	int rt = -2, rtB = -2; // the "northern-lights" buffer (320x180), made on first use; rtB: the blurred copy (the GPU cannot read the target it draws into), -1 = not available (CPU blur)
	~NorthernLights() override { if (rt >= 0) plat_rt_free(rt); if (rtB >= 0) plat_rt_free(rtB); } // Ended: buffer.Dispose()
	NorthernLights() {
		strands.resize(3);
		for (Strand &s : strands) s.reset(decoRandF());
		for (int i = 0; i < 50; i++) { px[i] = (float)decoRandI(320); py[i] = (float)decoRandI(180); pspeed[i] = (float)(4 + decoRandI(10)); pcolor[i] = pick(); }
		texSub = findSub("northernlights");
	}
	void update() override {
		if (visible) {
			timer += DT;
			for (Strand &s : strands) {
				s.percent += DT / s.duration;
				s.alpha = approach(s.alpha, s.percent < 1.f ? 1.f : 0.f, DT);
				if (s.alpha <= 0.f && s.percent >= 1.f) s.reset(0.f);
				for (Node &n : s.nodes) n.sineOffset += DT;
			}
			for (int i = 0; i < 50; i++) py[i] += pspeed[i] * DT;
		}
		Backdrop::update();
	}
	void render(float, float) override {
		// the buffer: the vertical gradient (020825 -> 170c2f), then the strands (texture 'northernlights', LinearWrap), the vertical blur, then the particle pixels
		bool blur = fxPassOn(FXP_NLBLUR);
		if (blur && rt == -2) rt = plat_rt_create(320, 180);
		if (blur && rt >= 0) { plat_rt_set(rt); plat_rt_clear(0x000000FFu); } else blur = false;
		const float c1[3] = {(float)0x02 / 255.f, (float)0x08 / 255.f, (float)0x25 / 255.f}, c2[3] = {(float)0x17 / 255.f, (float)0x0c / 255.f, (float)0x2f / 255.f};
		PVtx g[6] = {styVtx(0, 0, c1[0], c1[1], c1[2], 1), styVtx(320, 0, c1[0], c1[1], c1[2], 1), styVtx(320, 180, c2[0], c2[1], c2[2], 1), styVtx(0, 0, c1[0], c1[1], c1[2], 1), styVtx(320, 180, c2[0], c2[1], c2[2], 1), styVtx(0, 180, c2[0], c2[1], c2[2], 1)};
		styTris(g, 6);
		if (texSub >= 0) {
			const Sub &u = subs[texSub]; static std::vector<PVtx> v; v.clear(); // reused: no allocation per frame
			auto V = [&](float x, float y, float tx, float ty, uint32_t col, float k) { PVtx p; p.x = x; p.y = y; p.u = tx * (float)u.w; p.v = ty * (float)u.h; p.r = (float)((col >> 24) & 255) / 255.f * k; p.g = (float)((col >> 16) & 255) / 255.f * k; p.b = (float)((col >> 8) & 255) / 255.f * k; p.a = k; v.push_back(p); };
			for (const Strand &s : strands) {
				if (s.nodes.empty()) continue;
				const Node *n1 = &s.nodes[0]; float y1 = offsetY + sinf(n1->sineOffset) * 3.f; // each node's sinf is computed once: segment i's end node is segment i + 1's start node
				for (size_t i = 1; i < s.nodes.size(); i++) {
					const Node *n2 = &s.nodes[i];
					float num = fminf(1.f, (float)i / 4.f) * alphaMul, num2 = fminf(1.f, (float)(s.nodes.size() - i) / 4.f) * alphaMul;
					float y2 = offsetY + sinf(n2->sineOffset) * 3.f;
					V(n1->x, n1->y + y1, n1->texOff, 1.f, n1->color, n1->bottomAlpha * s.alpha * num);
					V(n1->x, n1->y - n1->height + y1, n1->texOff, 0.05f, n1->color, n1->topAlpha * s.alpha * num);
					V(n2->x, n2->y - n2->height + y2, n2->texOff, 0.05f, n2->color, n2->topAlpha * s.alpha * num2);
					V(n1->x, n1->y + y1, n1->texOff, 1.f, n1->color, n1->bottomAlpha * s.alpha * num);
					V(n2->x, n2->y - n2->height + y2, n2->texOff, 0.05f, n2->color, n2->topAlpha * s.alpha * num2);
					V(n2->x, n2->y + y2, n2->texOff, 1.f, n2->color, n2->bottomAlpha * s.alpha * num2);
					n1 = n2; y1 = y2;
				}
			}
			for (PVtx &p : v) { p.u += (float)u.x; p.v += (float)u.y; } // the strand positions are buffer (screen) coordinates; the texture sits at the page origin
			if (!v.empty()) plat_tris(u.page, v.data(), (int)v.size(), u.w, u.h);
		}
		if (blur) {
			if (rtB == -2) { rtB = plat_rt_create(320, 180); if (rtB < 0) rtB = -1; }
			int shown = rt;
			if (rtB >= 0) { plat_rt_set(rtB); plat_rt_clear(0x00000000u); if (northernLightsBlurGpu(rt, rtB)) shown = rtB; else { plat_rt_set(-1); northernLightsBlur(rt); } }
			else northernLightsBlur(rt);
			plat_rt_set(-1); plat_rt_blit(shown, RT_BLIT_OVER, 0.f, 0.f, 320.f, 180.f);
		}
		for (int i = 0; i < 50; i++) styPixel(styMod(px[i] - camX * 0.2f, 320.f), styMod(py[i] - camY * 0.2f, 180.f), pcolor[i], 255);
	}
};
struct FinalBossStarfield : Backdrop {
	struct Particle { float x, y, dx, dy, speed; uint32_t color; float dirApproach; };
	float alpha = 1.f; Particle p[200];
	FinalBossStarfield() {
		useSpritebatch = false;
		static const uint32_t cols[4] = {0x030c1b00u, 0x0b031b00u, 0x1b031900u, 0x0f030100u};
		for (Particle &t : p) { t.speed = decoRandRange(500.f, 1200.f); t.dx = -1.f; t.dy = 0.f; t.dirApproach = decoRandRange(0.25f, 4.f); t.x = (float)decoRandI(384); t.y = (float)decoRandI(244); t.color = cols[decoRandI(4)]; }
	}
	void update() override {
		Backdrop::update();
		if (visible && alpha > 0.f) {
			float vx = -1.f, vy = 0.f;
			const Room &r = map.rooms[curRoom]; if (r.bottom() - r.top() > r.right() - r.left()) { vx = 0.f; vy = -1.f; } // Level.Bounds.Height > Width
			float target = atan2f(vy, vx);
			for (Particle &t : p) {
				t.x += t.dx * t.speed * DT; t.y += t.dy * t.speed * DT;
				float val = styLerpAngleApproach(atan2f(t.dy, t.dx), target, t.dirApproach * DT);
				t.dx = cosf(val); t.dy = sinf(val);
			}
		}
	}
	void render(float cx, float cy) override {
		std::vector<PVtx> v; v.reserve(1206);
		float k = alpha;
		auto bl = [&](float x, float y) { v.push_back(styVtx(x, y, 0, 0, 0, k)); }; // Color.Black * Alpha (premultiplied: rgb 0, alpha = Alpha)
		bl(-10, -10); bl(330, -10); bl(330, 190); bl(-10, -10); bl(330, 190); bl(-10, 190);
		for (const Particle &t : p) {
			float num2 = styClampedMap(t.speed, 0.f, 1200.f, 1.f, 64.f), num3 = styClampedMap(t.speed, 0.f, 1200.f, 3.f, 0.6f);
			float dx = t.dx, dy = t.dy, perx = -dy, pery = dx;
			float x = -32.f + styMod(t.x - cx * 0.9f, 384.f), y = -32.f + styMod(t.y - cy * 0.9f, 244.f);
			float v2x = x - dx * num2 * 0.5f - perx * num3, v2y = y - dy * num2 * 0.5f - pery * num3;
			float v3x = x + dx * num2 - perx * num3, v3y = y + dy * num2 - pery * num3;
			float v4x = x + dx * num2 * 0.5f + perx * num3, v4y = y + dy * num2 * 0.5f + pery * num3;
			float v5x = x - dx * num2 + perx * num3, v5y = y - dy * num2 + pery * num3;
			float cr = (float)((t.color >> 24) & 255) / 255.f * k, cg = (float)((t.color >> 16) & 255) / 255.f * k, cb = (float)((t.color >> 8) & 255) / 255.f * k;
			v.push_back(styVtx(v2x, v2y, cr, cg, cb, k)); v.push_back(styVtx(v3x, v3y, cr, cg, cb, k)); v.push_back(styVtx(v4x, v4y, cr, cg, cb, k));
			v.push_back(styVtx(v2x, v2y, cr, cg, cb, k)); v.push_back(styVtx(v4x, v4y, cr, cg, cb, k)); v.push_back(styVtx(v5x, v5y, cr, cg, cb, k));
		}
		styTris(v.data(), (int)v.size());
	}
};
