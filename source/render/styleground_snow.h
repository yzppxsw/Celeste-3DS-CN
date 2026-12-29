// styleground_snow.h - declarations from render/styleground_snow.cpp that other modules use.
#pragma once

struct StySine { // Monocle SineWave: Counter wraps at 8 PI, Update advances 2 PI * Frequency per second
	float counter = 0.f, frequency = 1.f, value = 0.f;
	void set(float c) { counter = fmodf(c + (float)M_PI * 8.f, (float)M_PI * 8.f); value = sinf(counter); }
	void update() { set(counter + (float)M_PI * 2.f * frequency * DT); }
	void randomize() { set(decoRandF() * ((float)M_PI * 2.f) * 2.f); }
};
struct Snow : Backdrop {
	struct Particle { float x, y; int color; float speed, sine; };
	float alpha = 1.f, visibleFade = 1.f, linearFade = 1.f;
	uint32_t colors[2];
	Particle particles[60];
	Snow(bool foreground) {
		if (foreground) { colors[0] = 0xFFFFFF00; colors[1] = 0x6495ED00; } // Color.White, Color.CornflowerBlue
		else { colors[0] = 0x33333300; colors[1] = 0x1A338000; }             // (0.2, 0.2, 0.2), (0.1, 0.2, 0.5): bytes round(c * 255)
		float smin = foreground ? 120.f : 40.f, smax = foreground ? 300.f : 100.f;
		for (Particle &p : particles) { // Particle.Init
			p.x = decoRandFM(320.f); p.y = decoRandFM(180.f);
			p.color = decoRandI(2);
			p.speed = decoRandRange(smin, smax);
			p.sine = decoRandFM((float)M_PI * 2.f);
		}
	}
	void update() override {
		Backdrop::update();
		visibleFade = approach(visibleFade, isVisible() ? 1.f : 0.f, DT * 2.f);
		if (fadeX) linearFade = fadeX->value(floorf(camX) + 160.f); // (scene as Level).Camera.X + 160
		for (int i = 0, n = (plat_low_power() || g_reduceDecor) ? 30 : 60; i < n; i++) {
			Particle &p = particles[i];
			p.x -= p.speed * DT;
			p.y += sinf(p.sine) * p.speed * 0.2f * DT;
			p.sine += DT;
		}
	}
	void render(float cx, float cy) override {
		if (alpha <= 0.f || visibleFade <= 0.f || linearFade <= 0.f) return;
		float s = alpha * visibleFade * linearFade;
		int a = (int)(255.f * s);
		if (a <= 0) return;
		for (int i = 0, n = (plat_low_power() || g_reduceDecor) ? 30 : 60; i < n; i++) {
			const Particle &p = particles[i];
			float px = fmodf(p.x - cx, 320.f), py = fmodf(p.y - cy, 180.f);
			if (px < 0.f) px += 320.f;
			if (py < 0.f) py += 180.f;
			rect(ceilf(px) - 1.f, ceilf(py) - 1.f, 1.f, 1.f, colors[p.color] | (uint32_t)a); // Draw.Pixel.DrawCentered(position, color)
		}
	}
};
struct WindSnowFG : Backdrop {
	float camOffX = 0.f, camOffY = 0.f; // CameraOffset
	float alpha = 1.f;
	float posX[240], posY[240]; StySine sines[16];
	float scaleX = 1.f, scaleY = 1.f, rotation = 0.f;
	const float loopWidth = 640.f, loopHeight = 360.f;
	float visibleFade = 1.f;
	int snowSub = -1;
	WindSnowFG() {
		for (int i = 0; i < 240; i++) { posX[i] = decoRandRange(0.f, loopWidth); posY[i] = decoRandRange(0.f, loopHeight); } // Calc.Random.Range(Vector2, Vector2)
		for (StySine &s : sines) { s.frequency = decoRandRange(0.8f, 1.2f); s.randomize(); }
		snowSub = findSub("particles/snow");
	}
	void update() override {
		Backdrop::update();
		visibleFade = approach(visibleFade, isVisible() ? 1.f : 0.f, DT * 2.f);
		for (StySine &s : sines) s.update();
		bool flag = windY == 0.f;
		if (flag) { scaleX = fmaxf(1.f, fabsf(windX) / 100.f); rotation = approach(rotation, 0.f, DT * 8.f); }
		else { scaleX = fmaxf(1.f, fabsf(windY) / 40.f); rotation = approach(rotation, -(float)M_PI / 2.f, DT * 8.f); }
		scaleY = 1.f / fmaxf(1.f, scaleX * 0.25f);
		for (int j = 0; j < ((plat_low_power() || g_reduceDecor) ? 120 : 240); j++) {
			float value = sines[j % 16].value, zx, zy;
			if (flag) { zx = windX + value * 10.f; zy = 20.f; } else { zx = 0.f; zy = windY * 3.f + value * 10.f; }
			posX[j] += zx * DT; posY[j] += zy * DT;
		}
	}
	void render(float cx, float cy) override {
		if (alpha <= 0.f || snowSub < 0) return;
		int a = (int)((float)(int)((float)colorA * visibleFade) * alpha); // Color * visibleFade * Alpha (the bytes truncate after each product)
		if (a <= 0) return;
		int num = windY == 0.f ? 240 : 144;
		if (plat_low_power() || g_reduceDecor) num /= 2;
		const Sub &u = subs[snowSub];
		plat_alpha = (float)a / 255.f;
		for (int i = 0; i < 240 && i < num; i++) {
			float x = posX[i] - (cx + camOffX), y = posY[i] - (cy + camOffY); // Camera.X / Y
			y = fmodf(y, loopHeight); if (y < 0.f) y += loopHeight;
			x = fmodf(x, loopWidth); if (x < 0.f) x += loopWidth;
			if (x < -8.f || x > 330.f || y < -8.f || y > 190.f) continue; // the 640x360 loop is wider than the 320x180 view
			drawSubRot(snowSub, x, y, u.w * 0.5f, u.h * 0.5f, scaleX, scaleY, rotation);
		}
		plat_alpha = 1.f;
	}
};
