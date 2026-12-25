// render_misc.h - declarations from entities/render_misc.cpp that other modules use.
#pragma once

int spArea();
void spPart(int s, int qx, int qy, int qw, int qh, float dx, float dy, uint32_t tint);
void spPartScaled(int s, int qx, int qy, int qw, int qh, float dx, float dy, float sx, float sy, uint32_t tint);
float wcm(float v, float lo, float hi, float a = 0.f, float b = 1.f);
struct WRipple { float pos, speed, height, pct, dur; };
struct WRay { float pos, pct, dur, width, len; };
struct WSurface {
	float px = 0, py = 0, ox = 0, oy = 0, timer = 0; int width = 0, body = 0;
	std::vector<WRipple> ripples; std::vector<WRay> rays; bool tension = false; float tPos = 0, tStr = 0; // the player's bottom tension
	void reset(WRay &r, float pct) { r.pos = prFloat() * (float)width; r.pct = pct; r.dur = prRange(2.f, 8.f); r.width = floorf(prRange(2.f, 16.f)); r.len = prRange(8.f, 128.f); }
	void init(float x, float y, float outx, float outy, float w, float bodyH) {
		px = x; py = y; ox = outx; oy = outy; width = (int)w; body = (int)bodyH;
		int n = (int)(w * 0.2f); rays.resize((size_t)n);
		for (WRay &r : rays) reset(r, prFloat());
	}
	float along(float x) const { return oy < 0.f ? x - (px - (float)width / 2.f) : (px + (float)width / 2.f) - x; } // GetPointAlong for a horizontal surface
	void doRipple(float x, float mult) {
		float spd = 80.f, dur = 3.f, p = along(x); int h = 2;
		if (width < 200) { dur *= wcm((float)width, 0.f, 200.f, 0.25f); mult *= wcm((float)width, 0.f, 200.f, 0.5f); }
		ripples.push_back({p, -spd, (float)h * mult, 0.f, dur}); ripples.push_back({p, spd, (float)h * mult, 0.f, dur});
	}
	void update() {
		timer += DT;
		for (int i = (int)ripples.size() - 1; i >= 0; i--) {
			WRipple &r = ripples[(size_t)i];
			if (r.pct > 1.f) { ripples.erase(ripples.begin() + i); continue; }
			r.pos += r.speed * DT;
			if (r.pos < 0.f || r.pos > (float)width) { r.speed = -r.speed; r.pos = fminf(fmaxf(r.pos, 0.f), (float)width); }
			r.pct += DT / r.dur;
		}
		for (WRay &r : rays) { if (r.pct > 1.f) reset(r, 0.f); r.pct += DT / r.dur; }
	}
	float height(float pos) const { // GetSurfaceHeight
		if (pos < 0.f || pos > (float)width) return 0.f;
		float num = 0.f;
		for (const WRipple &r : ripples) {
			float d = fabsf(r.pos - pos), v = d < 12.f ? wcm(d, 0.f, 16.f, 1.f, -0.75f) : wcm(d, 16.f, 32.f, -0.75f, 0.f);
			float t = 1.f - r.pct; num += v * r.height * t * t * t;
		}
		num = fminf(fmaxf(num, -4.f), 4.f);
		if (tension) { float t = wcm(fabsf(tPos - pos), 0.f, 24.f, 1.f, 0.f); float o = 1.f - t; num += (1.f - o * o * o) * tStr * 12.f; }
		float val = pos / (float)width;
		num *= wcm(val, 0.f, 0.1f, 0.5f); num *= wcm(val, 0.9f, 1.f, 1.f, 0.5f);
		num += sinf(timer + pos * 0.1f);
		return num + 6.f;
	}
};
struct AdState {
	int type = -1, room = -1, idx = -1; int lastFrame = -1; int mark = -1, mark2 = -1; float f0 = 0, f1 = 0;
	std::vector<uint32_t> dpart; DotNetRandom rnd; std::vector<Sprite> spr; std::vector<LavaRectC> lava; std::vector<WSurface> water; float c[3] = {0, 0, 0}; bool flagA = false, flagB = false; float v[12] = {0}; // v: entities/render_pickups.cpp (wigglers, sine counters)
};
extern std::deque<AdState> adStates;
AdState &adGet(const Ent &e, bool *fresh = nullptr);
bool adTick(AdState &a);
Sprite adMake(const char *id, const char *anim);
void adSprOutline(Sprite &s, float ex, float ey, float cx, float cy);
void trigSpikesDraw(const Ent &e, float cx, float cy);
void snowballDraw(const Ent &e, float cx, float cy);
void oshiroDraw(const Ent &e, float cx, float cy);
void templeGateDraw(const Ent &e, float cx, float cy);
void wallBoosterDraw(const Ent &e, float cx, float cy);
void coreToggleDraw(const Ent &e, float cx, float cy);
void clutterSwitchDraw(const Ent &e, float cx, float cy);
void lavaBlockDraw(const Ent &e, float cx, float cy, bool front);
void fireBallDraw(const Ent &e, float cx, float cy);
void risingLavaRender(float cx, float cy);
void swapBlockDraw(const Ent &e, float cx, float cy, bool front);
void moveBlockDraw(const Ent &e, float cx, float cy, bool front);
void waterDraw(const Ent &e, float cx, float cy);
void mpSwirlDraw(float px, float py);
void mpDebrisDraw(float px, float py);
void portalDraw(const Ent &e, float cx, float cy, int part = -1);
void curtainDraw(const Ent &e, float cx, float cy, bool front);
bool trigSpikesHasDust(const Ent &e);
void trigSpikesRenderDust(const Ent &e, float cx, float cy);
