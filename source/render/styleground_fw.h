// styleground_fw.h - declarations from render/styleground_fw.cpp that other modules use.
#pragma once

void styRectF(float x, float y, float w, float h, uint32_t rgb00, int a);
uint32_t styHexRGB(const char *h);
std::vector<int> styFrames(const char *prefix);
float styLerpClamp(float a, float b, float t);
struct Planets : Backdrop {
	struct Planet { int sub; float x, y; };
	std::vector<Planet> planets;
	Planets(int count, const std::string &size) {
		std::string prefix = "bgs/10/" + size; std::vector<int> tex = styFrames(prefix.c_str());
		planets.resize((size_t)(count > 0 ? count : 0));
		for (Planet &p : planets) {
			p.sub = tex.empty() ? -1 : tex[(size_t)decoRandI((int)tex.size())]; // Calc.Random.Choose(list)
			p.x = decoRandFM(640.f); p.y = decoRandFM(360.f);
		}
	}
	void render(float cx, float cy) override {
		int a = (int)((float)colorA * fadeAlphaMultiplier); uint32_t tint = colorRGB | (uint32_t)(a > 255 ? 255 : a);
		if (a <= 0) return;
		for (const Planet &p : planets) {
			if (p.sub < 0) continue;
			const Sub &u = subs[(size_t)p.sub];
			float x = -32.f + styMod(p.x - cx * scrollX, 640.f), y = -32.f + styMod(p.y - cy * scrollY, 360.f);
			drawSub(p.sub, x, y, (float)u.w * 0.5f, (float)u.h * 0.5f, 1.f, 1.f, tint); // MTexture.DrawCentered(position, color)
		}
	}
};
struct Starfield : Backdrop {
	struct Star { int sub; float x, y; uint32_t rgb; int a; int nodeIndex; float nodePercent, distance, sine; };
	float flowSpeed; std::vector<float> yNodes; Star stars[128];
	Starfield(uint32_t color, float speed) {
		colorRGB = color & 0xFFFFFF00u; flowSpeed = speed; // Color = color
		float num = decoRandFM(180.f); int n2 = 0;
		while (n2 < 15) { yNodes.push_back(num); n2++; num += (float)(decoRandI(2) ? 1 : -1) * (16.f + decoRandFM(24.f)); } // Calc.Random.Choose(-1, 1)
		for (int i = 0; i < 4; i++) yNodes[yNodes.size() - 1 - (size_t)i] = styLerpClamp(yNodes[yNodes.size() - 1 - (size_t)i], yNodes[0], 1.f - (float)i / 4.f);
		std::vector<int> tex = styFrames("particles/starfield/");
		for (Star &s : stars) {
			float num3 = decoRandFM(1.f);
			s.nodeIndex = decoRandI((int)yNodes.size() - 1); s.nodePercent = decoRandFM(1.f); s.distance = 4.f + num3 * 20.f; s.sine = decoRandFM((float)M_PI * 2.f);
			target(s, s.x, s.y);
			s.rgb = colorRGB; s.a = (int)(255.f + (0.f - 255.f) * (num3 * 0.5f)); // Color.Lerp(Color, Color.Transparent, num3 * 0.5f): the premultiplied bytes fade with alpha
			float idx = easeCubeIn(1.f - num3) * (float)tex.size(); idx = idx < 0.f ? 0.f : idx > (float)tex.size() - 1.f ? (float)tex.size() - 1.f : idx;
			s.sub = tex.empty() ? -1 : tex[(size_t)(int)idx];
		}
	}
	void target(const Star &s, float &ox, float &oy) const { // GetTargetOfStar
		float ax = (float)(s.nodeIndex * 32), ay = yNodes[(size_t)s.nodeIndex], bx = (float)((s.nodeIndex + 1) * 32), by = yNodes[(size_t)s.nodeIndex + 1];
		float px = ax + (bx - ax) * s.nodePercent, py = ay + (by - ay) * s.nodePercent;
		float dx = bx - ax, dy = by - ay, len = sqrtf(dx * dx + dy * dy); if (len != 0.f) { dx /= len; dy /= len; } else { dx = dy = 0.f; } // SafeNormalize
		ox = px + (-dy) * s.distance * sinf(s.sine); oy = py + dx * s.distance * sinf(s.sine);
	}
	void update() override {
		Backdrop::update();
		for (Star &s : stars) {
			s.sine += DT * flowSpeed; s.nodePercent += DT * 0.25f * flowSpeed;
			if (s.nodePercent >= 1.f) {
				s.nodePercent -= 1.f; s.nodeIndex++;
				if (s.nodeIndex >= (int)yNodes.size() - 1) { s.nodeIndex = 0; s.x -= 448.f; }
			}
			float tx, ty; target(s, tx, ty); s.x += (tx - s.x) / 50.f; s.y += (ty - s.y) / 50.f;
		}
	}
	void render(float cx, float cy) override {
		for (const Star &s : stars) {
			if (s.sub < 0) continue;
			const Sub &u = subs[(size_t)s.sub];
			float x = -64.f + styMod(s.x - cx * scrollX, 448.f), y = -16.f + styMod(s.y - cy * scrollY, 212.f);
			int a = (int)((float)s.a * fadeAlphaMultiplier); if (a <= 0) continue;
			drawSub(s.sub, x, y, (float)u.w * 0.5f, (float)u.h * 0.5f, 1.f, 1.f, s.rgb | (uint32_t)(a > 255 ? 255 : a));
		}
	}
};
struct RainFG : Backdrop {
	struct Particle { float x, y, sx, sy, rotation, scaleX; };
	float alpha = 1.f, visibleFade = 1.f, linearFade = 1.f; Particle particles[240];
	static void init(Particle &p) {
		p.x = -32.f + decoRandFM(384.f); p.y = -32.f + decoRandFM(244.f);
		p.rotation = (float)M_PI / 2.f + decoRandRange(-0.05f, 0.05f);
		float len = decoRandRange(200.f, 600.f);
		p.sx = cosf(p.rotation) * len; p.sy = sinf(p.rotation) * len; // Calc.AngleToVector(rotation, length)
		p.scaleX = 4.f + (sqrtf(p.sx * p.sx + p.sy * p.sy) - 200.f) / 400.f * 12.f; // Scale = (.., 1)
	}
	RainFG() { for (Particle &p : particles) init(p); }
	void update() override {
		Backdrop::update();
		bool flag = isVisible(); lvRaining = flag; // Level.Raining = IsVisible(level)
		visibleFade = approach(visibleFade, flag ? 1.f : 0.f, DT * (flag ? 10.f : 0.25f));
		if (fadeX) linearFade = fadeX->value(camX + 160.f);
		for (Particle &p : particles) { p.x += p.sx * DT; p.y += p.sy * DT; }
	}
	void render(float cx, float cy) override {
		if (alpha <= 0.f || visibleFade <= 0.f || linearFade <= 0.f) return;
		static int px = -2; if (px == -2) px = findSub("jn/px"); if (px < 0) return; // Draw.Pixel
		const Sub &u = subs[(size_t)px];
		int a = (int)(255.f * 0.5f * alpha * linearFade * visibleFade); // HexToColor("161933") * 0.5 * Alpha * linearFade * visibleFade
		if (a <= 0) return;
		uint32_t tint = styHexRGB("161933") | (uint32_t)a;
		for (const Particle &p : particles) {
			float x = styMod(p.x - cx - 32.f, 384.f), y = styMod(p.y - cy - 32.f, 244.f);
			// off screen (the wrap box 384 x 244 is larger than the view, which ends at x 320 and y 186.4): a streak points down (PI / 2 +- 0.05), under 1 px wide to each side of x
			if (!plat_zoomOn && (x - 1.f > (float)VIEW_W + 4.f || y - p.scaleX * 0.5f - 0.1f > 190.f)) continue;
			drawSubRot(px,x, y, (float)u.w * 0.5f, (float)u.h * 0.5f, p.scaleX / (float)u.w, 1.f / (float)u.h, p.rotation, tint); // DrawCentered(position, color, scale, rotation)
		}
	}
};
struct StardustFG : Backdrop {
	struct Particle { float x, y, percent, duration, dx, dy, speed, spin; int color; };
	Particle particles[50]; float fade = 0.f, scaleX = 1.f, scaleY = 1.f;
	static uint32_t colorOf(int i) { static const char *c[3] = {"4cccef", "f243bd", "42f1dd"}; return styHexRGB(c[i]); }
	void reset(int i, float p) {
		Particle &t = particles[i];
		t.percent = p; t.x = (float)decoRandI(320); t.y = (float)decoRandI(180);
		t.speed = (float)(4 + decoRandI(10)); t.spin = decoRandRange(0.25f, (float)M_PI * 6.f); t.duration = decoRandRange(1.f, 4.f);
		float an = decoRandFM((float)M_PI * 2.f); t.dx = cosf(an); t.dy = sinf(an);
		t.color = decoRandI(3);
	}
	StardustFG() { for (int i = 0; i < 50; i++) reset(i, decoRandF()); }
	void update() override {
		Backdrop::update();
		bool horiz = windY == 0.f; float zx = 0.f, zy = 0.f;
		if (horiz) { scaleX = fmaxf(1.f, fabsf(windX) / 100.f); scaleY = 1.f; zx = windX; }
		else { scaleX = 1.f; scaleY = fmaxf(1.f, fabsf(windY) / 40.f); zy = windY * 2.f; }
		for (int i = 0; i < 50; i++) {
			Particle &t = particles[i];
			if (t.percent >= 1.f) reset(i, 0.f);
			t.percent += DT / t.duration;
			t.x += (t.dx * t.speed + zx) * DT; t.y += (t.dy * t.speed + zy) * DT;
			// Direction.Rotate(Spin * dt) is a statement on a returned value in the decompile: the direction never turns (same as PixelField)
		}
		fade = approach(fade, visible ? 1.f : 0.f, DT);
	}
	void render(float cx, float cy) override {
		if (fade <= 0.f) return;
		for (const Particle &t : particles) {
			float x = styMod(t.x - cx, 320.f), y = styMod(t.y - cy, 180.f), p = t.percent;
			float num = p < 0.7f ? styClampedMap(p, 0.f, 0.3f) : styClampedMap(p, 0.7f, 1.f, 1.f, 0.f);
			num *= fadeAlphaMultiplier;
			styRectF(x, y, scaleX, scaleY, colorOf(t.color), (int)(255.f * (fade * num)));
		}
	}
};
struct BlackholeBG : Backdrop {
	enum Strengths { Mild, Medium, High, Wild };
	struct StreamParticle { int color, sub; float percent, speed, nx, ny; };
	struct BhParticle { int color; float nx, ny, percent; };
	struct SpiralDebris { int color; float percent, offset; };
	float alpha = 1.f, scale = 1.f, direction = 1.f, strengthMultiplier = 1.f, centerOffsetX = 0.f, centerOffsetY = 0.f, offsetOffsetX = 0.f, offsetOffsetY = 0.f;
	int strength = Mild;
	StreamParticle streams[50]; BhParticle particles[220]; SpiralDebris spirals[10];
	int streamSub[50], spiralSub[10];
	PVtx streamVerts[300], spiralVerts[720]; // positions (relative to the centre) and colours are rebuilt in update; the texture coordinates are set up in the constructor
	uint32_t colorsMild[3], colorsWild[3]; uint32_t colorsLerp[3], colorsLerpBlack[3][20], colorsLerpTransparent[3][20]; // premultiplied 0xRRGGBBAA
	float centerX = 160.f, centerY = 90.f, offsetX = 0.f, offsetY = 0.f, shakeX = 0.f, shakeY = 0.f, spinTime = 0.f;
	bool checkedFlag = false; int rt = -2; int bgSub = -2;
	static constexpr uint32_t bgColorInner = 0x000000FFu, bgColorOuterMild = 0x512a8bFFu, bgColorOuterWild = 0xbd2192FFu;
	~BlackholeBG() { if (rt >= 0) plat_rt_free(rt); }
	static uint32_t mul(uint32_t c, float s) { // Color * float (premultiplied: every byte, truncating)
		uint32_t o = 0; for (int k = 0; k < 4; k++) { int v = (int)((float)((c >> (k * 8)) & 0xFF) * s); v = v < 0 ? 0 : v > 255 ? 255 : v; o |= (uint32_t)v << (k * 8); } return o;
	}
	int streamCount() const { return (int)styLerpClamp(30.f, 50.f, (strengthMultiplier - 1.f) / 3.f); }   // StreamCount: MathHelper.Lerp, no clamp needed here (0..1 inputs)
	int particleCount() const { return (int)styLerpClamp(150.f, 220.f, (strengthMultiplier - 1.f) / 3.f); }
	int spiralCount() const { return (int)styLerpClamp(0.f, 10.f, (strengthMultiplier - 1.f) / 3.f); }
	static void setUV(PVtx *v, int sub, float f0, float f1) { // a quad as two triangles, u spanning [f0, f1] of the frame's packed rect
		const Sub &u = subs[(size_t)sub];
		float l = (float)u.x + f0 * (float)u.tw, r = (float)u.x + f1 * (float)u.tw, t = (float)u.y, b = (float)u.y + (float)u.th;
		v[0].u = l; v[0].v = t; v[1].u = r; v[1].v = t; v[2].u = r; v[2].v = b; v[3].u = l; v[3].v = t; v[4].u = r; v[4].v = b; v[5].u = l; v[5].v = b;
	}
	BlackholeBG() {
		colorsMild[0] = mul(styHexRGB("6e3199") | 0xFF, 0.8f); colorsMild[1] = mul(styHexRGB("851f91") | 0xFF, 0.8f); colorsMild[2] = mul(styHexRGB("3026b0") | 0xFF, 0.8f);
		colorsWild[0] = styHexRGB("ca4ca7") | 0xFF; colorsWild[1] = styHexRGB("b14cca") | 0xFF; colorsWild[2] = styHexRGB("ca4ca7") | 0xFF;
		memset(colorsLerp, 0, sizeof colorsLerp); memset(colorsLerpBlack, 0, sizeof colorsLerpBlack); memset(colorsLerpTransparent, 0, sizeof colorsLerpTransparent);
		memset(streamVerts, 0, sizeof streamVerts); memset(spiralVerts, 0, sizeof spiralVerts);
		std::vector<int> tex = styFrames("bgs/10/blackhole/particle");
		auto choose = [&]() { return tex.empty() ? -1 : tex[(size_t)decoRandI((int)tex.size())]; };
		for (int i = 0; i < 50; i++) {
			int sub = choose(); streamSub[i] = streams[i].sub = sub;
			streams[i].percent = decoRandF(); streams[i].speed = decoRandRange(0.2f, 0.4f);
			float an = decoRandF() * ((float)M_PI * 2.f); streams[i].nx = cosf(an); streams[i].ny = sinf(an);
			streams[i].color = decoRandI(3);
			if (sub >= 0) setUV(&streamVerts[i * 6], sub, 0.f, 1.f);
		}
		for (int j = 0; j < 10; j++) {
			int sub = choose(); streams[j].sub = sub; spiralSub[j] = sub; // the decompile overwrites streams[j].Texture here (it is never read again)
			spirals[j].percent = decoRandF(); spirals[j].offset = decoRandFM((float)M_PI * 2.f); spirals[j].color = decoRandI(3);
			if (sub >= 0) for (int k = 0; k < 12; k++) setUV(&spiralVerts[(j * 12 + k) * 6], sub, (float)k / 12.f, (float)(k + 1) / 12.f);
		}
		for (BhParticle &p : particles) { p.percent = decoRandF(); float an = decoRandF() * ((float)M_PI * 2.f); p.nx = cosf(an); p.ny = sinf(an); p.color = decoRandI(3); }
	}
	void snapStrength(int s) { strength = s; strengthMultiplier = 1.f + (float)s; sessSetCounter("blackhole_strength", s); }
	void nextStrength(int s) { strength = s; sessSetCounter("blackhole_strength", s); }
	static void setCol(PVtx &v, uint32_t c) { v.r = (float)((c >> 24) & 255) / 255.f; v.g = (float)((c >> 16) & 255) / 255.f; v.b = (float)((c >> 8) & 255) / 255.f; v.a = (float)(c & 255) / 255.f; }
	static void quad(PVtx *v, const uint32_t col[4], const float pos[4][2]) { // AssignVertColors / AssignVertPosition: corner order (a, b, c, a, c, d)
		static const int corner[6] = {0, 1, 2, 0, 2, 3};
		for (int k = 0; k < 6; k++) { setCol(v[k], col[corner[k]]); v[k].x = pos[corner[k]][0]; v[k].y = pos[corner[k]][1]; }
	}
	void update() override {
		Backdrop::update();
		if (!checkedFlag) { snapStrength(sessGetCounter("blackhole_strength")); checkedFlag = true; } // GetCounter >= 0 always (a missing counter reads 0)
		if (!visible) return;
		strengthMultiplier = approach(strengthMultiplier, 1.f + (float)strength, DT * 0.1f);
		if (sceneOnInterval(0.05f)) {
			for (int i = 0; i < 3; i++) {
				colorsLerp[i] = colorLerp(colorsMild[i], colorsWild[i], (strengthMultiplier - 1.f) / 3.f);
				for (int j = 0; j < 20; j++) {
					colorsLerpBlack[i][j] = mul(colorLerp(colorsLerp[i], 0x000000FFu, (float)j / 19.f), fadeAlphaMultiplier);
					colorsLerpTransparent[i][j] = mul(colorLerp(colorsLerp[i], 0x00000000u, (float)j / 19.f), fadeAlphaMultiplier);
				}
			}
		}
		float num = 1.f + (strengthMultiplier - 1.f) * 0.7f; int sc = streamCount(), nv = 0;
		auto newNormal = [&](float &nx, float &ny) { float an = decoRandF() * ((float)M_PI * 2.f); nx = cosf(an); ny = sinf(an); };
		for (int k = 0; k < sc; k++) {
			StreamParticle &s = streams[k];
			s.percent += s.speed * DT * num * direction;
			if (s.percent >= 1.f && direction > 0.f) { newNormal(s.nx, s.ny); s.percent -= 1.f; }
			else if (s.percent < 0.f && direction < 0.f) { newNormal(s.nx, s.ny); s.percent += 1.f; }
			float p = s.percent, n3 = easeCubeIn(styClampedMap(p, 0.f, 0.8f)), n4 = easeCubeIn(styClampedMap(p, 0.2f, 1.f));
			float nx = s.nx, ny = s.ny, px = -ny, py = nx; // Normal.Perpendicular()
			float v2x = nx * 16.f + nx * (1.f - n3) * 200.f, v2y = ny * 16.f + ny * (1.f - n3) * 200.f, n5 = (1.f - n3) * 8.f;
			uint32_t ca = colorsLerpBlack[s.color][(int)(n3 * 0.6f * 19.f)];
			float v3x = nx * 16.f + nx * (1.f - n4) * 280.f, v3y = ny * 16.f + ny * (1.f - n4) * 280.f, n6 = (1.f - n4) * 8.f;
			uint32_t cc = colorsLerpBlack[s.color][(int)(n4 * 0.6f * 19.f)];
			const float pos[4][2] = {{v2x - px * n5, v2y - py * n5}, {v2x + px * n5, v2y + py * n5}, {v3x + px * n6, v3y + py * n6}, {v3x - px * n6, v3y - py * n6}};
			const uint32_t col[4] = {ca, ca, cc, cc};
			quad(&streamVerts[nv], col, pos); nv += 6;
		}
		float num7 = strengthMultiplier * 0.25f; int pc = particleCount();
		for (int l = 0; l < pc; l++) {
			BhParticle &p = particles[l];
			p.percent += DT * num7 * direction;
			if (p.percent >= 1.f && direction > 0.f) { newNormal(p.nx, p.ny); p.percent -= 1.f; }
			else if (p.percent < 0.f && direction < 0.f) { newNormal(p.nx, p.ny); p.percent += 1.f; }
		}
		float num8 = 0.2f + (strengthMultiplier - 1.f) * 0.1f; int spc = spiralCount();
		uint32_t val4 = mul(colorLerp(colorLerp(bgColorOuterMild, bgColorOuterWild, (strengthMultiplier - 1.f) / 3.f), 0xFFFFFFFFu, 0.1f), 0.8f);
		int n9 = 0;
		for (int m = 0; m < spc; m++) {
			SpiralDebris &sp = spirals[m];
			sp.percent += streams[m].speed * DT * num8 * direction;
			if (sp.percent >= 1.f && direction > 0.f) { sp.offset = decoRandFM((float)M_PI * 2.f); sp.percent -= 1.f; }
			else if (sp.percent < 0.f && direction < 0.f) { sp.offset = decoRandFM((float)M_PI * 2.f); sp.percent += 1.f; }
			float num10 = sp.offset, num11 = styClampedMap(sp.percent, 0.f, 0.8f), num12 = styClampedMap(sp.percent, 0.f, 1.f);
			for (int n = 0; n < 12; n++) {
				float num13 = 1.f - styLerpClamp(num11, num12, (float)n / 12.f), num14 = 1.f - styLerpClamp(num11, num12, (float)(n + 1) / 12.f);
				float a5 = num13 * (20.f + (float)n * 0.2f) + num10, v5x = cosf(a5), v5y = sinf(a5);
				float v6x = v5x * num13 * 200.f, v6y = v5y * num13 * 200.f, n15 = num13 * (4.f + strengthMultiplier * 4.f);
				float a7 = num14 * (20.f + (float)(n + 1) * 0.2f) + num10, v7x = cosf(a7), v7y = sinf(a7);
				float v8x = v7x * num14 * 200.f, v8y = v7y * num14 * 200.f, n16 = num14 * (4.f + strengthMultiplier * 4.f);
				uint32_t a3 = colorLerp(val4, 0x000000FFu, (1.f - num13) * 0.5f), b2 = colorLerp(val4, 0x000000FFu, (1.f - num14) * 0.5f);
				const float pos[4][2] = {{v6x + v5x * n15, v6y + v5y * n15}, {v8x + v7x * n16, v8y + v7y * n16}, {v8x - v7x * n16, v8y - v7y * n16}, {v6x - v5x * n15, v6y - v5y * n15}};
				const uint32_t col[4] = {a3, b2, b2, a3};
				quad(&spiralVerts[n9], col, pos); n9 += 6;
			}
		}
		float cwx = 0.f, cwy = 0.f; // Level.Wind
		cwx = windX; cwy = windY;
		float tcx = 160.f + cwx * 0.15f + centerOffsetX, tcy = 90.f + cwy * 0.15f + centerOffsetY, k1 = 1.f - powf(0.01f, DT);
		centerX += (tcx - centerX) * k1; centerY += (tcy - centerY) * k1;
		float tox = -cwx * 0.25f + offsetOffsetX, toy = -cwy * 0.25f + offsetOffsetY;
		offsetX += (tox - offsetX) * k1; offsetY += (toy - offsetY) * k1;
		if (sceneOnInterval(0.025f)) { float an = decoRandFM((float)M_PI * 2.f), len = 2.f * (strengthMultiplier - 1.f); shakeX = cosf(an) * len; shakeY = sinf(an) * len; }
		spinTime += (2.f + strengthMultiplier) * DT;
	}
	// BeforeRender: the buffer (320x180): the portal-texture spiral, spiral debris, streams, then the particle rects
	void draw() {
		if (bgSub == -2) bgSub = findSub("objects/temple/portal/portal");
		plat_rt_set(rt); plat_rt_clear(bgColorInner);
		uint32_t outer = colorLerp(bgColorOuterMild, bgColorOuterWild, (strengthMultiplier - 1.f) / 3.f);
		float spin1 = fmodf(spinTime, 1.f);
		if (bgSub >= 0) {
			const Sub &u = subs[(size_t)bgSub];
			for (int i = 0; i < 20; i++) {
				float num = (1.f - spin1) * 0.05f + (float)i / 20.f;
				uint32_t color = colorLerp(bgColorInner, outer, easeSineOut(num < 0.f ? 0.f : num > 1.f ? 1.f : num));
				float sc = styClampedMap(num, 0.f, 1.f, 0.1f, 4.f), rot = (float)M_PI * 2.f * num;
				drawSubRot(bgSub, centerX + offsetX * num + shakeX * (1.f - num), centerY + offsetY * num + shakeY * (1.f - num), (float)u.w * 0.5f, (float)u.h * 0.5f, sc, sc, rot, (color & 0xFFFFFF00u) | 0xFFu);
			}
		}
		auto drawVerts = [&](PVtx *src, int n, int sub) { // GFX.DrawVertices with Matrix.CreateTranslation(center): the triangles sample the packed texture page of the frame
			if (n <= 0 || sub < 0) return;
			std::vector<PVtx> t(src, src + n); for (PVtx &p : t) { p.x += centerX; p.y += centerY; }
			plat_tris(subs[(size_t)sub].page, t.data(), n);
		};
		auto pageOf = [&](const int *list, int count) { for (int i = 0; i < count; i++) if (list[i] >= 0) return list[i]; return -1; };
		if (spiralCount() > 0) drawVerts(spiralVerts, spiralCount() * 12 * 6, pageOf(spiralSub, 10));
		if (streamCount() > 0) drawVerts(streamVerts, streamCount() * 6, pageOf(streamSub, 50));
		int pc = particleCount();
		for (int j = 0; j < pc; j++) {
			float num2 = easeCubeIn(fmaxf(0.f, fminf(particles[j].percent, 1.f)));
			float x = centerX + particles[j].nx * styClampedMap(num2, 1.f, 0.f, 8.f, 220.f), y = centerY + particles[j].ny * styClampedMap(num2, 1.f, 0.f, 8.f, 220.f);
			uint32_t c = colorsLerpTransparent[particles[j].color][(int)(num2 * 19.f)]; int a = (int)(c & 255);
			float n3 = 1.f + (1.f - num2) * 1.5f;
			if (a <= 0) continue;
			uint32_t rgb = 0; for (int k = 1; k < 4; k++) { int v = (int)(((c >> (k * 8)) & 0xFF) * 255 / a); rgb |= (uint32_t)(v > 255 ? 255 : v) << (k * 8); } // premultiplied -> straight
			styRectF(x - n3 / 2.f, y - n3 / 2.f, n3, n3, rgb, a);
		}
		plat_rt_set(-1);
	}
	void render(float, float) override {
		if (rt == -2) rt = plat_rt_create(320, 180);
		if (rt < 0) return; // no render target (host build): nothing is drawn
		draw();
		float a = fadeAlphaMultiplier * alpha; // Draw.SpriteBatch.Draw(buffer, centre, bounds, White * FadeAlphaMultiplier * Alpha, 0, centre, Scale)
		plat_rt_draw(rt, RT_BLEND_ALPHA, a); // Scale (always 1: no caller sets it) is not applied
	}
};
