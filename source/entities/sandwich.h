// sandwich.h - declarations from entities/sandwich.cpp that other modules use.
#pragma once

struct LavaRectC {
	float px = 0, py = 0, fade = 16.f, spikey = 0, smallWave = 1.f, bigWave = 4.f, curveAmp = 12.f, updateMult = 1.f, timer = 0, width = 0, height = 0;
	int onlyMode = 0, step = 4; // OnlyModes: 0 None, 1 OnlyTop, 2 OnlyBottom
	float surf[3] = {1, 1, 1}, edge[3] = {0.8235294f, 0.8235294f, 0.8235294f}, center[3] = {0.6627451f, 0.6627451f, 0.6627451f}; // Color.White / LightGray / DarkGray
	struct Bubble { float x, y, speed, alpha; }; struct SBub { float x = -1.f, frame = 0; };
	std::vector<Bubble> bubbles; std::vector<SBub> sbubs; int sbIdx = 0;
	void resize(float w, float h, int st) {
		width = w; height = h; step = st; timer = prFloat() * 100.f;
		bubbles.resize((size_t)(w * h * 0.005f)); sbubs.assign((size_t)fmaxf(4.f, (float)bubbles.size() * 0.25f), SBub());
		for (Bubble &b : bubbles) { b.x = 1.f + prFloat() * (w - 2.f); b.y = prFloat() * h; b.speed = floorf(prRange(4.f, 12.f)); b.alpha = prRange(0.4f, 0.8f); }
	}
	static float sin01(float v) { return (1.f + sinf(v)) / 2.f; }
	float wave(int st, float length) const {
		int num = st * step;
		float num2 = onlyMode != 0 ? 1.f : clampedMap01((float)num, 0.f, length * 0.1f) * (clampedMap01((float)num, length * 0.9f, length) * -1.f + 1.f);
		float n3 = sin01((float)num * 0.25f + timer * 4.f) * smallWave;
		n3 += sin01((float)num * 0.05f + timer * 0.5f) * bigWave;
		if (st % 2 == 0) n3 += spikey;
		if (onlyMode != 0) { float t = (float)num / length; float yoyo = t <= 0.5f ? t * 2.f : 1.f - (t - 0.5f) * 2.f; n3 += (1.f - yoyo) * curveAmp; }
		return n3 * num2;
	}
	void update(int surfaceBubbleAnims) {
		timer += updateMult * DT;
		for (Bubble &b : bubbles) {
			b.y -= updateMult * b.speed * DT;
			if (b.y < 2.f - wave((int)(b.x / (float)step), width)) {
				b.y = height - 1.f;
				if (prFloat() < 0.75f) { SBub &s = sbubs[(size_t)sbIdx]; s.x = b.x; s.frame = 0; sbIdx = (sbIdx + 1) % (int)sbubs.size(); }
			}
		}
		for (SBub &s : sbubs) if (s.x >= 0.f) { s.frame += DT * 6.f; if (s.frame >= (float)surfaceBubbleAnims) s.x = -1.f; }
	}
	// geometry (local coordinates) -> vertex list
	static void vtx(std::vector<PVtx> &o, float x, float y, const float *c, float u, float v) { PVtx p; p.x = x; p.y = y; p.u = u; p.v = v; p.r = c[0]; p.g = c[1]; p.b = c[2]; p.a = 1.f; o.push_back(p); }
	void quad(std::vector<PVtx> &o, float u, float v, float ax, float ay, const float *ca, float bx, float by, const float *cb, float cx, float cy, const float *cc, float dx, float dy, const float *cd) const {
		vtx(o, ax, ay, ca, u, v); vtx(o, bx, by, cb, u, v); vtx(o, cx, cy, cc, u, v); vtx(o, ax, ay, ca, u, v); vtx(o, cx, cy, cc, u, v); vtx(o, dx, dy, cd, u, v);
	}
	void edgeGeo(std::vector<PVtx> &o, float u, float v, float ax, float ay, float bx, float by, float fadeV, float insetFade) const {
		float dx = ax - bx, dy = ay - by, len = sqrtf(dx * dx + dy * dy);
		float num2 = onlyMode == 0 ? insetFade / len : 0.f, num3 = len / (float)step;
		float nx = bx - ax, ny = by - ay, nl = sqrtf(nx * nx + ny * ny); if (nl > 0) { nx /= nl; ny /= nl; }
		float px2 = -ny, py2 = nx; // Perpendicular()
		for (int i = 1; (float)i <= num3; i++) {
			float t0 = (float)(i - 1) / num3, t1 = (float)i / num3;
			float w4 = wave(i - 1, len), w5 = wave(i, len);
			float v3x = ax + (bx - ax) * t0, v3y = ay + (by - ay) * t0, v4x = v3x - px2 * w4, v4y = v3y - py2 * w4;
			float v5x = ax + (bx - ax) * t1, v5y = ay + (by - ay) * t1, v6x = v5x - px2 * w5, v6y = v5y - py2 * w5;
			float m0 = t0 * (1.f - num2 - num2) + num2, m1 = t1 * (1.f - num2 - num2) + num2; // ClampedMap(t, 0, 1, num2, 1 - num2)
			float v7x = ax + (bx - ax) * m0, v7y = ay + (by - ay) * m0, v8x = ax + (bx - ax) * m1, v8y = ay + (by - ay) * m1;
			quad(o, u, v, v4x + px2, v4y + py2, edge, v6x + px2, v6y + py2, edge, v8x + px2 * (fadeV - w5), v8y + py2 * (fadeV - w5), center, v7x + px2 * (fadeV - w4), v7y + py2 * (fadeV - w4), center);
			quad(o, u, v, v7x + px2 * (fadeV - w4), v7y + py2 * (fadeV - w4), center, v8x + px2 * (fadeV - w5), v8y + py2 * (fadeV - w5), center, v8x + px2 * fadeV, v8y + py2 * fadeV, center, v7x + px2 * fadeV, v7y + py2 * fadeV, center);
			quad(o, u, v, v4x, v4y, surf, v6x, v6y, surf, v6x + px2, v6y + py2, surf, v4x + px2, v4y + py2, surf);
		}
	}
	void build(std::vector<PVtx> &o, float u, float v) const {
		float fx = fminf(fade, width / 2.f), fy = fminf(fade, height / 2.f), W = width, H = height;
		if (onlyMode == 0) {
			edgeGeo(o, u, v, 0, 0, W, 0, fy, fx); edgeGeo(o, u, v, W, 0, W, H, fx, fy); edgeGeo(o, u, v, W, H, 0, H, fy, fx); edgeGeo(o, u, v, 0, H, 0, 0, fx, fy);
			quad(o, u, v, fx, fy, center, W - fx, fy, center, W - fx, H - fy, center, fx, H - fy, center);
		} else if (onlyMode == 1) {
			edgeGeo(o, u, v, 0, 0, W, 0, fy, 0.f);
			quad(o, u, v, 0, fy, center, W, fy, center, W, H, center, 0, H, center);
		} else {
			edgeGeo(o, u, v, W, H, 0, H, fy, 0.f);
			quad(o, u, v, 0, 0, center, W, 0, center, W, H - fy, center, 0, H - fy, center);
		}
	}
};
void lrRender(const LavaRectC &r, float ex, float ey, float cx, float cy);
extern const float RL_HOT[3][3];
extern const float RL_COLD[3][3];
struct SandLava {
	bool waiting = false, iceMode = false, leaving = false, persistent = false, visible = false, collidable = true, removed = false;
	float startX = 0, x = 0, y = 0, lerp = 0, transitionStartY = 0, delay = 0, leaveTimer = -1.f, tweenT = 0, tweenFrom = 0, tweenTo = 0; // tweenT: the Invincible bounce's Tween.Set(0.4, CubeOut) time left
	LavaRectC bottom, top;
	SoundSource loopSfx; // rising_threat (room_state = iceMode, rising = moving), at (Width / 2, 0)
};
extern std::deque<SandLava> slv;
void sandwichUpdate(bool onlyLeaving = false);
