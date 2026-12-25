// wipes.h - declarations from render/wipes.cpp that other modules use.
#pragma once

struct WV { float x, y; };
extern uint32_t wipeColor;
void wipeTris(const std::vector<WV> &v);
void wipeRect(float x, float y, float w, float h);
struct AngledWipe : ScreenWipe {
	AngledWipe(bool wipeIn, std::function<void()> c = nullptr): ScreenWipe(wipeIn, c) {}
	void render() override {
		if (removed) return;
		std::vector<WV> v;
		float num = 183.33333f, num2 = -64.f, num3 = 1984.f;
		for (int i = 0; i < 6; i++) {
			float num5 = num2, num6 = -10.f + (float)i * num, num7 = 0.f, num8 = (float)i / 6.f;
			float num9 = (WipeIn ? (1.f - num8) : num8) * 0.3f;
			if (Percent > num9) num7 = fminf(1.f, (Percent - num9) / 0.7f);
			if (WipeIn) num7 = 1.f - num7;
			float num10 = num3 * num7;
			v.push_back({num5, num6}); v.push_back({num5 + num10, num6}); v.push_back({num5, num6 + num});
			v.push_back({num5 + num10, num6}); v.push_back({num5 + num10 + 64.f, num6 + num}); v.push_back({num5, num6 + num});
		}
		if (WipeIn) for (WV &p : v) { p.x = 1920.f - p.x; p.y = 1080.f - p.y; }
		wipeTris(v);
	}
};
struct DropWipe : ScreenWipe {
	float meetings[10];
	DropWipe(bool wipeIn, std::function<void()> c = nullptr): ScreenWipe(wipeIn, c) { for (int i = 0; i < 10; i++) meetings[i] = 0.05f + owRandFloat() * 0.9f; }
	void render() override {
		if (removed) return;
		float num = WipeIn ? (1.f - Percent) : Percent, num2 = 192.f;
		if (num >= 0.995f) { wipeRect(-10.f, -10.f, 1940.f, 1100.f); return; }
		for (int i = 0; i < 10; i++) {
			float num3 = (float)i / 10.f, num4 = (WipeIn ? (1.f - num3) : num3) * 0.3f;
			if (num > num4) {
				float num5 = easeCubeIn(fminf(1.f, (num - num4) / 0.7f));
				float num6 = 1080.f * meetings[i] * num5, num7 = 1080.f * (1.f - meetings[i]) * num5;
				wipeRect((float)i * num2 - 1.f, -10.f, num2 + 2.f, num6 + 10.f);
				wipeRect((float)i * num2 - 1.f, 1080.f - num7, num2 + 2.f, num7 + 10.f);
			}
		}
	}
};
struct WindWipe : ScreenWipe {
	int t = 40, columns, rows;
	WindWipe(bool wipeIn, std::function<void()> c = nullptr): ScreenWipe(wipeIn, c) { columns = 1920 / t + 1; rows = 1080 / t + 1; }
	void render() override {
		if (removed) return;
		float num = (float)(columns * rows);
		bool runOn = false; float runX = 0.f, runY = 0.f, runEnd = 0.f;
		for (int i = 0; i < columns; i++) for (int j = 0; j < rows; j++) {
			if (j == 0 && runOn) { wipeRect(runX, runY, (float)t, runEnd - runY); runOn = false; }
			int num3 = WipeIn ? (columns - i - 1) : i;
			float num4 = (float)((j + num3 % 2) % 2 * (rows + j / 2) + (j + num3 % 2 + 1) % 2 * (j / 2) + num3 * rows) / num * 0.5f;
			float num5 = num4 + 300.f / num;
			float num6 = (fmaxf(num4, fminf(num5, WipeIn ? (1.f - Percent) : Percent)) - num4) / (num5 - num4);
			float num7 = ((float)i - 0.5f) * (float)t, num8 = ((float)j - 0.5f) * (float)t - (float)t * 0.5f * num6;
			float num10 = num8 + (float)t * num6;
			if (num10 > num8) { // cells of one column that touch exactly (this cell starts where the previous one ended) are one rect: the same pixels, a fraction of the draws
				if (runOn && runX == num7 && runEnd == num8) runEnd = num10;
				else { if (runOn) wipeRect(runX, runY, (float)t, runEnd - runY); runOn = true; runX = num7; runY = num8; runEnd = num10; }
			} else if (runOn) { wipeRect(runX, runY, (float)t, runEnd - runY); runOn = false; }
		}
		if (runOn) { wipeRect(runX, runY, (float)t, runEnd - runY); runOn = false; }
	}
};
struct FallWipe : ScreenWipe {
	FallWipe(bool wipeIn, std::function<void()> c = nullptr): ScreenWipe(wipeIn, c) {}
	void render() override {
		if (removed) return;
		float p = Percent;
		WV val{960.f, 1080.f - 2160.f * p}, val2{-10.f, 2160.f * (1.f - p)}, val3{1930.f, 2160.f * (1.f - p)};
		std::vector<WV> v(9);
		if (!WipeIn) {
			v[0] = val; v[1] = val2; v[2] = val3; v[3] = val2; v[4] = val3; v[5] = {val2.x, val2.y + 1080.f + 10.f};
			v[6] = val3; v[8] = {val3.x, val3.y + 1080.f + 10.f}; v[7] = {val2.x, val2.y + 1080.f + 10.f};
		} else {
			v[0] = {val2.x, val.y - 1080.f - 10.f}; v[1] = {val3.x, val.y - 1080.f - 10.f}; v[2] = val; v[3] = {val2.x, val.y - 1080.f - 10.f}; v[4] = val; v[5] = val2;
			v[6] = {val3.x, val.y - 1080.f - 10.f}; v[7] = val3; v[8] = val;
		}
		for (WV &q : v) q.y = 1080.f - q.y;
		wipeTris(v);
	}
};
struct KeyDoorWipe : ScreenWipe {
	KeyDoorWipe(bool wipeIn, std::function<void()> c = nullptr): ScreenWipe(wipeIn, c) {}
	void render() override {
		if (removed) return;
		const int num = 1090, num2 = 540;
		float num3 = WipeIn ? (1.f - Percent) : Percent;
		float num4 = easeSineInOut(fminf(1.f, num3 / 0.5f));
		float num5 = easeSineInOut(1.f - fminf(fmaxf((num3 - 0.5f) / 0.3f, 0.f), 1.f));
		float num6 = num4, num7 = 1.f + (1.f - num4) * 0.5f;
		float num8 = 960.f * num4, num9 = 128.f * num5 * num6, num10 = 128.f * num5 * num7;
		float num11 = (float)num2 - (float)num2 * 0.3f * num5 * num7, num12 = (float)num2 + (float)num2 * 0.5f * num5 * num7;
		std::vector<WV> v;
		auto ell = [&](float ang) { return WV{num8 + cosf(ang) * num9, num11 + sinf(ang) * num10}; };
		float a0 = 0.f, a1 = 0.f;
		v.push_back({-10.f, -10.f}); v.push_back({num8, -10.f}); v.push_back({num8, num11 - num10});
		for (int i = 1; i <= 8; i++) {
			a0 = -(float)M_PI / 2.f - (float)(i - 1) / 8.f * ((float)M_PI / 2.f); a1 = -(float)M_PI / 2.f - (float)i / 8.f * ((float)M_PI / 2.f);
			v.push_back({-10.f, -10.f}); v.push_back(ell(a0)); v.push_back(ell(a1));
		}
		v.push_back({-10.f, -10.f}); v.push_back({num8 - num9, num11}); v.push_back({-10.f, (float)num});
		for (int j = 1; j <= 6; j++) {
			a0 = (float)M_PI - (float)(j - 1) / 8.f * ((float)M_PI / 2.f); a1 = (float)M_PI - (float)j / 8.f * ((float)M_PI / 2.f);
			v.push_back({-10.f, (float)num}); v.push_back(ell(a0)); v.push_back(ell(a1));
		}
		v.push_back({-10.f, (float)num}); v.push_back(ell(a1)); v.push_back({num8 - num9 * 0.8f, num12});
		v.push_back({-10.f, (float)num}); v.push_back({num8 - num9 * 0.8f, num12}); v.push_back({num8, num12});
		v.push_back({-10.f, (float)num}); v.push_back({num8, num12}); v.push_back({num8, (float)num});
		wipeTris(v);
		for (WV &p : v) p.x = 1920.f - p.x;
		wipeTris(v);
	}
};
struct HeartWipe : ScreenWipe {
	HeartWipe(bool wipeIn, std::function<void()> c = nullptr): ScreenWipe(wipeIn, c) {}
	void render() override {
		if (removed) return;
		float num = ((WipeIn ? Percent : (1.f - Percent)) - 0.2f) / 0.8f;
		if (num <= 0.f) { wipeRect(-1.f, -1.f, 1922.f, 1082.f); return; }
		WV val{960.f, 540.f};
		float num2 = 1920.f * 0.75f * num, num3 = 1920.f * num, num4 = -0.25f, num5 = -(float)M_PI / 2.f;
		WV val2{val.x + (0.f - cosf(num4)) * num2, val.y + (0.f - num2) / 2.f};
		auto at = [&](float ang) { return WV{val2.x + cosf(ang) * num2, val2.y + sinf(ang) * num2}; };
		std::vector<WV> v;
		for (int i = 1; i <= 16; i++) {
			float a1 = num4 + (num5 - num4) * ((float)(i - 1) / 16.f), a2 = num4 + (num5 - num4) * ((float)i / 16.f);
			v.push_back({val.x, 0.f - num3}); v.push_back(at(a1)); v.push_back(at(a2));
		}
		v.push_back({val.x, 0.f - num3}); v.push_back({val2.x, val2.y - num2}); v.push_back({0.f - num3, 0.f - num3});
		v.push_back({0.f - num3, 0.f - num3}); v.push_back({val2.x, val2.y - num2}); v.push_back({0.f - num3, val2.y});
		float num7 = (float)M_PI * 3.f / 4.f;
		for (int j = 1; j <= 16; j++) {
			float a3 = -(float)M_PI / 2.f - (float)(j - 1) / 16.f * num7, a4 = -(float)M_PI / 2.f - (float)j / 16.f * num7;
			v.push_back({0.f - num3, val2.y}); v.push_back(at(a3)); v.push_back(at(a4));
		}
		WV val3 = at(-(float)M_PI / 2.f - num7), val4{val.x, val.y + num2 * 1.8f};
		v.push_back({0.f - num3, val2.y}); v.push_back(val3); v.push_back({0.f - num3, 1080.f + num3});
		v.push_back({0.f - num3, 1080.f + num3}); v.push_back(val3); v.push_back(val4);
		v.push_back({0.f - num3, 1080.f + num3}); v.push_back(val4); v.push_back({val.x, 1080.f + num3});
		wipeTris(v);
		for (WV &p : v) p.x = 1920.f - p.x;
		wipeTris(v);
	}
};
// StarfieldWipe (Farewell): 64 five-pointed stars drift right across a 2920-wide band and grow with CubeIn(Percent); past 80 % a horizontal band
// opens from the middle. The original draws them into WipeTarget and subtracts it from the screen: wiping in, the scene shows only through the
// stars / band (black elsewhere); wiping out, the stars / band are black. Here: out = the triangles filled black, in = every view row's gaps
// between the shapes filled black.
struct StarfieldWipe : ScreenWipe {
	struct Star { float x, y, sine, sineDistance, speed, scale, rotation; };
	Star stars[64]; WV shape[5]; bool hasDrawn = false;
	StarfieldWipe(bool wipeIn, std::function<void()> c = nullptr): ScreenWipe(wipeIn, c) {
		for (int i = 0; i < 5; i++) shape[i] = {cosf((float)i / 5.f * (float)M_PI * 2.f), sinf((float)i / 5.f * (float)M_PI * 2.f)};
		for (int j = 0; j < 64; j++) { // Star(scale = (j / 64) ^ 5)
			Star &s = stars[j]; s.scale = (float)pow((double)j / 64.0, 5.0); float num = 1.f - s.scale;
			s.x = (float)(int)owRandRange(0, 2920);                                                 // Calc.Random.Range(0, 2920)
			float sign = owRandFloat() < 0.5f ? -1.f : 1.f;                                         // Calc.Random.Choose(-1, 1)
			s.y = 1080.f * (0.5f + sign * num * (0.25f + owRandFloat(0.25f)));                      // * Range(0.25, 0.5)
			s.sine = owRandFloat((float)M_PI * 2.f); s.sineDistance = s.scale * 1080.f * 0.05f;
			s.speed = (0.5f + (1.f - s.scale) * 0.5f) * 1920.f * 0.05f; s.rotation = owRandFloat((float)M_PI * 2.f);
		}
	}
	void update() override {
		ScreenWipe::update();
		for (Star &s : stars) { s.x += s.speed * DT; s.sine += (1.f - s.scale) * 8.f * DT; s.rotation += (1.f - s.scale) * DT; }
	}
	void shapes(std::vector<WV> &v) const { // BeforeRender: DrawStar per star (3 pentagon triangles + 5 point triangles), Matrix rotation * scale * translation
		float k = easeCubeIn(Percent);
		for (const Star &s : stars) {
			float tx = -500.f + fmodf(s.x, 2920.f), ty = (float)((double)s.y + sin((double)s.sine) * (double)s.sineDistance);
			float sc = (0.1f + s.scale * 0.9f) * 1080.f * 0.8f * k, cr = cosf(s.rotation), sr = sinf(s.rotation);
			auto T = [&](WV p) { return WV{(p.x * cr - p.y * sr) * sc + tx, (p.x * sr + p.y * cr) * sc + ty}; };
			for (int i = 1; i < 4; i++) { v.push_back(T(shape[0])); v.push_back(T(shape[i])); v.push_back(T(shape[i + 1])); }
			for (int j = 0; j < 5; j++) {
				WV a = shape[j], b = shape[(j + 1) % 5]; float dx = a.x - b.x, dy = a.y - b.y, l = sqrtf(dx * dx + dy * dy);
				if (l > 0.f) { dx /= l; dy /= l; }
				WV m{(a.x + b.x) * 0.5f - dy, (a.y + b.y) * 0.5f + dx}; // (a + b) / 2 + (a - b).SafeNormalize().TurnRight()  (TurnRight: (-y, x))
				v.push_back(T(a)); v.push_back(T(m)); v.push_back(T(b));
			}
		}
	}
	void render() override {
		if (removed) return;
		if ((WipeIn && Percent <= 0.01f) || (!WipeIn && Percent >= 0.99f)) { wipeRect(-1.f, -1.f, 1922.f, 1082.f); return; }
		std::vector<WV> v; shapes(v);
		float bandH = Percent > 0.8f ? (Percent - 0.8f) / 0.2f * 1082.f : 0.f, bandY = (1080.f - bandH) * 0.5f; // Draw.Rect(-1, (1080 - num) / 2, 1922, num)
		if (!WipeIn) { wipeTris(v); if (bandH > 0.f) wipeRect(-1.f, bandY, 1922.f, bandH); return; }
		std::vector<std::pair<float, float>> spans;
		for (int y = 0; y < UI_H; y++) { // the complement of the shapes, one view row at a time
			float wy = ((float)y + 0.5f) / HS; spans.clear();
			if (bandH > 0.f && wy >= bandY && wy < bandY + bandH) { continue; } // the band spans the whole width
			for (size_t i = 0; i + 2 < v.size(); i += 3) {
				float lo = 1e9f, hi = -1e9f;
				for (int e = 0; e < 3; e++) {
					WV a = v[i + e], b = v[i + (e + 1) % 3];
					if ((a.y <= wy && b.y > wy) || (b.y <= wy && a.y > wy)) { float x = a.x + (wy - a.y) / (b.y - a.y) * (b.x - a.x); lo = fminf(lo, x); hi = fmaxf(hi, x); }
				}
				if (hi > lo) spans.push_back({lo * HS, hi * HS});
			}
			std::sort(spans.begin(), spans.end());
			float x = 0.f;
			for (const auto &s : spans) { if (s.first > x) rect(x, (float)y, fminf(s.first, (float)UI_W) - x, 1, wipeColor); x = fmaxf(x, s.second); if (x >= UI_W) break; }
			if (x < UI_W) rect(x, (float)y, (float)UI_W - x, 1, wipeColor);
		}
	}
};
struct DreamWipe : ScreenWipe {
	struct Circle { float x, y, radius, delay; };
	static const int circleColumns = 15, circleRows = 8;
	Circle circles[(circleColumns + 2) * (circleRows + 2)];
	DreamWipe(bool wipeIn, std::function<void()> c = nullptr): ScreenWipe(wipeIn, c) {
		int num = 1920 / circleColumns, num2 = 1080 / circleRows, n = 0;
		for (int j = 0; j < circleColumns + 2; j++) for (int k = 0; k < circleRows + 2; k++) {
			circles[n].x = ((float)(j - 1) + 0.2f + owRandFloat(0.6f)) * (float)num;
			circles[n].y = ((float)(k - 1) + 0.2f + owRandFloat(0.6f)) * (float)num2;
			circles[n].delay = owRandFloat(0.05f) + (float)(WipeIn ? (circleColumns - j) : j) * 0.018f;
			circles[n].radius = WipeIn ? (400.f * (Duration - circles[n].delay)) : 0.f;
			n++;
		}
	}
	void update() override {
		ScreenWipe::update();
		for (Circle &c : circles) {
			if (!WipeIn) { c.delay -= RAW_DT; if (c.delay <= 0.f) c.radius += RAW_DT * 400.f; }
			else if (c.radius > 0.f) c.radius -= RAW_DT * 400.f;
			else c.radius = 0.f;
		}
	}
	void render() override { // DreamWipe.Render: a 32-segment fan per circle
		if (removed) return;
		float xyr[(circleColumns + 2) * (circleRows + 2) * 3]; int n = 0;
		for (const Circle &c : circles) {
			if (c.radius <= 0.f) continue;
			xyr[n * 3] = c.x * HS; xyr[n * 3 + 1] = c.y * HS; xyr[n * 3 + 2] = c.radius * HS; n++;
		}
		if (n == 0) return;
		drawCalls += n;
		if (plat_circles32(xyr, n, wipeColor)) return;
		for (int i = 0; i < n; i++) { // no static circle on this platform: the same triangles one by one
			const float cx = xyr[i * 3], cy = xyr[i * 3 + 1], r = xyr[i * 3 + 2];
			float ax = cx + r, ay = cy;
			for (int k = 0; k < 32; k++) {
				const float a = (float)(k + 1) / 32.f * 6.2831855f, bx = cx + cosf(a) * r, by = cy + sinf(a) * r;
				plat_tri(cx, cy, ax, ay, bx, by, wipeColor); ax = bx; ay = by;
			}
		}
	}
};
