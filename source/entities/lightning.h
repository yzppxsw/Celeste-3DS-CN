// lightning.h - declarations from entities/lightning.cpp that other modules use.
#pragma once

struct LgData { float toggleOffset = 0, sx = 0, sy = 0, ex = 0, ey = 0, moveTime = 0, at = 0; bool moves = false, backward = false, started = false, disappearing = false; };
extern std::deque<LgData> lgd;
void clearLightning();
int lgRandInt(int a, int b);
uint32_t lgRandSeed();
float lgW(const Ent &e);
float lgH(const Ent &e);
struct LgBolt { // LightningRenderer.Bolt: the coroutine Run() as a state machine (Coroutine: a wait of t seconds is counted down frame by frame, the code after it runs the frame after it reaches 0)
	std::vector<float> nx, ny; bool visible = false; float size = 0, gap = 0, alpha = 0, flash = 0, scale = 1.f; uint32_t seed = 0, color = 0;
	int state = 0, k = 0; float wait = 0; bool init = false;
	void update() {
		if (!init) { init = true; wait = prRange(0.f, 4.f); state = 0; return; } // yield return Calc.Random.Range(0f, 4f) (the first MoveNext on the first Update)
		if (wait > 0.f) wait -= DT; else step();
		flash = approach(flash, 0.f, DT * 2.f);
	}
	void build() {
		const float W = 160.f, H = 160.f; float lx[6], ly[6], mx[3], my[3];
		for (int i = 0; i < 3; i++) {
			float vx, vy; int c = lgRandInt(0, 4);
			if (c == 0) { vx = 0.f; vy = (float)lgRandInt(8, 160 - 16); } else if (c == 1) { vx = (float)lgRandInt(8, 160 - 16); vy = 0.f; }
			else if (c == 2) { vx = W; vy = (float)lgRandInt(8, 160 - 16); } else { vx = (float)lgRandInt(8, 160 - 16); vy = H; }
			float ix, iy; if (vx <= 0.f || vx >= W) { ix = W - vx; iy = vy; } else { ix = vx; iy = H - vy; }
			lx[i * 2] = vx; ly[i * 2] = vy; lx[i * 2 + 1] = ix; ly[i * 2 + 1] = iy;
		}
		for (int j = 0; j < 3; j++) { mx[j] = prRange(0.25f, 0.75f) * W; my[j] = prRange(0.25f, 0.75f) * H; }
		nx.clear(); ny.clear();
		for (int i = 0; i < 6; i++) {
			nx.push_back(lx[i]); ny.push_back(ly[i]);
			int best = 0; float bd = (mx[0] - lx[i]) * (mx[0] - lx[i]) + (my[0] - ly[i]) * (my[0] - ly[i]); // Calc.ClosestTo
			for (int j = 1; j < 3; j++) { float dd = (mx[j] - lx[i]) * (mx[j] - lx[i]) + (my[j] - ly[i]) * (my[j] - ly[i]); if (dd < bd) { bd = dd; best = j; } }
			nx.push_back(mx[best]); ny.push_back(my[best]);
		}
		float px = mx[2], py = my[2];
		for (int j = 0; j < 3; j++) { nx.push_back(px); ny.push_back(py); nx.push_back(mx[j]); ny.push_back(my[j]); px = mx[j]; py = my[j]; }
	}
	void step() {
		switch (state) {
		case 0: build(); flash = 1.f; visible = true; size = 5.f; gap = 0.f; alpha = 1.f; k = 0; state = 1; seed = lgRandSeed(); wait = 0.1f; k = 1; return; // loop top: first seed + yield 0.1
		case 1: if (k < 4) { seed = lgRandSeed(); wait = 0.1f; k++; return; } k = 0; state = 2; /* fallthrough */
		case 2: // for k in 0..4: [visible = false] yield 0.05 + k * 0.02; ...
			if (!settings.DisableFlashes) visible = false;
			wait = 0.05f + (float)k * 0.02f; state = 3; return;
		case 3: { float num = (float)k / 5.f; visible = true; size = (1.f - num) * 5.f; gap = num; alpha = 1.f - num; seed = lgRandSeed(); wait = 0.025f; state = 4; return; }
		case 4: k++; if (k < 5) { if (!settings.DisableFlashes) visible = false; wait = 0.05f + (float)k * 0.02f; state = 3; return; }
			visible = false; wait = prRange(4.f, 8.f); state = 0; return;
		}
	}
};
struct LgEdge { int ent; float ax, ay, bx, by, minx, miny, maxx, maxy; bool visible; };
struct LightningRendererState {
	std::vector<int> list; std::unordered_set<int64_t> tiles; std::vector<LgEdge> edges; std::vector<LgBolt> bolts;
	uint32_t edgeSeed = 0, leapSeed = 0; bool dirty = false, updateSeeds = true; float fade = 0; bool drawEdges = true; uint64_t sig = 0; bool boltsInit = false; int rt = -2;
	std::vector<PVtx> verts;
};
extern LightningRendererState lr;
float lgRight(const Ent &e);
float lgBottom(const Ent &e);
void lightningAmbienceRoomLoaded(); // Level.LoadLevel: LightningRenderer.StartAmbience / StopAmbience
void lightningAmbienceStop();
