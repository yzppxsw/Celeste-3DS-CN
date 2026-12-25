// clutter.cpp - the Celestial Resort clutter (3A):
//   ClutterBlockGenerator (Celeste/ClutterBlockGenerator.cs): covers the room's red / green / yellow clutter rects (ClutterBlockBase) with
//     objects/resortclutter/<colour>_NN images and links them into the Above / Below weight graph;
//   ClutterBlock (Celeste/ClutterBlock.cs, Depth -9998): floats on a wave unless it rests on the ground; the player standing on it
//     (or climbing its open side) weighs it and everything under it down;
//   ClutterAbsorbEffect (Celeste/ClutterAbsorbEffect.cs, Depth -10001, TransitionUpdate): flies the clutter into the ClutterCabinets
//     when a ClutterSwitch is pressed (ClutterSwitch.AbsorbRoutine), then closes the cabinets.
// Deviation: Calc.Random is the time-seeded global RNG in the original. The generator's shuffle / texture pick use a position hash,
// the absorb effect a private DotNetRandom.
#include "game_internal.h"

std::vector<ClBlock> clBlocks;
std::unordered_map<long long, int> clGrid; // top-left tile (tx, ty) -> index into clBlocks
static int clRoomX = 0, clRoomY = 0;

// ---- ClutterBlockGenerator
void clutterGenerate() { // Init + Add (every ClutterBlockBase of the room, in entity order) + Generate, as Level.LoadLevel runs them
	clBlocks.clear(); clGrid.clear();
	if (curRoom < 0) return;
	const Room &rm = map.rooms[(size_t)curRoom];
	bool any = false;
	for (const Ent &e : ents) if (e.type == E_CLUTTER && !e.removed && e.d.flags >= 0 && e.d.flags < 3) any = true;
	if (!any) return; // Init only runs when the level has clutter
	clRoomX = rm.x; clRoomY = rm.y;
	int columns = rm.w / 8, rows = rm.h / 8 + 1;
	struct Tile { int color = -1; bool wall = false; int block = -1; bool empty() const { return !wall && color == -1; } };
	std::vector<Tile> tiles((size_t)(columns * rows));
	auto T = [&](int i, int j) -> Tile & { return tiles[(size_t)(i * rows + j)]; };
	bool enabled[3];
	for (int k = 0; k < 3; k++) { char f[40]; snprintf(f, sizeof f, "oshiro_clutter_cleared_%d", k); enabled[k] = !hasFlag(f); }
	struct TSet { int cols, rows; std::vector<int> subs; };
	static std::vector<TSet> sets[3]; static bool setsBuilt = false;
	if (!setsBuilt) { // the texture sets by size, largest first (GetAtlasSubtextures("objects/resortclutter/<Colour>_"))
		setsBuilt = true;
		static const char *cn[3] = {"red", "green", "yellow"};
		for (int c = 0; c < 3; c++) {
			for (int n = 0; n < 100; n++) {
				char nm[64]; snprintf(nm, sizeof nm, "objects/resortclutter/%s_%02d", cn[c], n);
				int s = findSub(nm); if (s < 0) continue;
				int cols = subs[(size_t)s].w / 8, rws = subs[(size_t)s].h / 8; TSet *ts = nullptr;
				for (TSet &t : sets[c]) if (t.cols == cols && t.rows == rws) { ts = &t; break; }
				if (!ts) { sets[c].push_back({cols, rws, {}}); ts = &sets[c].back(); }
				ts->subs.push_back(s);
			}
			std::stable_sort(sets[c].begin(), sets[c].end(), [](const TSet &a, const TSet &b) { return a.cols * a.rows > b.cols * b.rows; });
		}
	}
	for (int i = 0; i < columns; i++) for (int j = 0; j < rows; j++) T(i, j).wall = solidTile(rm.x / 8 + i, rm.y / 8 + j); // SolidsData[LevelSolidOffset + (i, j)] != '0'
	std::vector<std::pair<int, int>> active;
	for (const Ent &e : ents) { // ClutterBlockGenerator.Add(x, y, w, h, colour)
		if (e.type != E_CLUTTER || e.removed || e.d.flags < 0 || e.d.flags > 2) continue;
		int c = e.d.flags; if (!enabled[c]) continue;
		int x = (e.d.x - rm.x) / 8, y = (e.d.y - rm.y) / 8, w = e.d.w / 8, h = e.d.h / 8;
		for (int i = std::max(0, x), ie = std::min(columns, x + w); i < ie; i++)
			for (int j = std::max(0, y), je = std::min(rows, y + h); j < je; j++) { T(i, j).color = c; active.push_back({i, j}); }
	}
	for (size_t i = active.size(); i > 1; i--) std::swap(active[i - 1], active[(size_t)e3Hash((int)i, (int)active.size(), 77) % i]); // active.Shuffle()
	for (auto &p : active) { // Generate
		if (T(p.first, p.second).block >= 0) continue;
		int color = T(p.first, p.second).color; const TSet *ts = nullptr;
		for (const TSet &t : sets[color]) {
			bool ok = true;
			if (p.first + t.cols <= columns && p.second + t.rows <= rows) {
				for (int i = p.first; ok && i < p.first + t.cols; i++) for (int j = p.second; ok && j < p.second + t.rows; j++) {
					const Tile &tl = T(i, j); if (tl.block >= 0 || tl.color != color) ok = false;
				}
				if (ok) { ts = &t; break; }
			}
		}
		if (!ts) continue;
		ClBlock b; b.x = rm.x + p.first * 8; b.y = rm.y + p.second * 8; b.color = color;
		b.sub = ts->subs[(size_t)e3Hash(p.first, p.second, 5) % ts->subs.size()]; // Calc.Random.Choose(textureSet.textures)
		b.w = subs[(size_t)b.sub].w; b.h = subs[(size_t)b.sub].h;
		int idx = (int)clBlocks.size();
		for (int i = p.first; i < p.first + ts->cols; i++) for (int j = p.second; j < p.second + ts->rows; j++) T(i, j).block = idx;
		clBlocks.push_back(b);
	}
	for (int k = 0; k < columns; k++) for (int l = 0; l < rows; l++) { // the open sides and the Below / Above graph
		int bi = T(k, l).block; if (bi < 0) continue;
		ClBlock &b = clBlocks[(size_t)bi];
		if (!b.topOpen && (l == 0 || T(k, l - 1).empty())) b.topOpen = true;
		if (!b.leftOpen && (k == 0 || T(k - 1, l).empty())) b.leftOpen = true;
		if (!b.rightOpen && (k == columns - 1 || T(k + 1, l).empty())) b.rightOpen = true;
		if (!b.onGround && l < rows - 1) {
			const Tile &t3 = T(k, l + 1);
			if (t3.wall) b.onGround = true;
			else if (t3.block >= 0 && t3.block != bi && std::find(b.below.begin(), b.below.end(), t3.block) == b.below.end()) {
				b.below.push_back(t3.block); clBlocks[(size_t)t3.block].above.push_back(bi);
			}
		}
	}
	std::function<void(int)> setAboveToOnGround = [&](int bi) { // SetAboveToOnGround
		for (int a : clBlocks[(size_t)bi].above) if (!clBlocks[(size_t)a].onGround) { clBlocks[(size_t)a].onGround = true; setAboveToOnGround(a); }
	};
	for (size_t i = 0; i < clBlocks.size(); i++) if (clBlocks[i].onGround) setAboveToOnGround((int)i);
	for (size_t i = 0; i < clBlocks.size(); i++) clGrid[((long long)(clBlocks[i].x / 8) << 32) ^ (unsigned)(clBlocks[i].y / 8)] = (int)i;
}

// ---- ClutterBlock
static void clWeightDown(int bi) { // WeightDown
	ClBlock &b = clBlocks[(size_t)bi];
	for (int k : b.below) clWeightDown(k);
	b.floatTarget = 0.f; b.floatDelay = 0.1f;
}
void clutterBlocksUpdate() { // ClutterBlock.Update of every block, in entity order (Depth -9998: after the Player)
	for (size_t i = 0; i < clBlocks.size(); i++) {
		ClBlock &b = clBlocks[i];
		if (b.removed || b.onGround) continue;
		if (b.floatDelay <= 0.f && !player.dead) {
			const Player &p = player;
			float L = (float)b.x, R = (float)(b.x + b.w), Tp = (float)b.y, B = (float)(b.y + b.h);
			bool climb = p.state == StClimb;
			if ((b.topOpen && p.right() > L && p.left() < R && p.bottom() >= Tp - 1.f && p.bottom() <= Tp + 4.f)
				| (climb && b.leftOpen && p.right() >= L - 1.f && p.right() < L + 4.f && p.bottom() > Tp && p.top() < B)
				| (climb && b.rightOpen && p.left() <= R + 1.f && p.left() > R - 4.f && p.bottom() > Tp && p.top() < B))
				clWeightDown((int)i);
		}
		b.floatTimer += DT;
		b.floatDelay -= DT;
		if (b.floatDelay <= 0.f) {
			float waveTarget = 0.f - ((float)sin((double)((float)(b.x / 16) * 0.25f + b.floatTimer * 2.f)) + 1.f) / 2.f - 1.f; // WaveTarget
			b.floatTarget = approach(b.floatTarget, waveTarget, DT * 4.f);
		}
	}
}
static inline int clDivCeil(int a, int b) { return a >= 0 ? (a + b - 1) / b : -((-a) / b); }
void clutterDrawBlock(const Ent &e, float cx, float cy, bool front) { // ClutterBlock.Render (Image.Y = floatTarget) of the blocks whose top-left tile lies in this rect
	if (!front || e.d.flags < 0 || e.d.flags > 2) return;
	static std::vector<int> hit; hit.clear();
	int tx0 = clDivCeil(e.x, 8), tx1 = clDivCeil(e.x + e.w, 8) - 1, ty0 = clDivCeil(e.y, 8), ty1 = clDivCeil(e.y + e.h, 8) - 1;
	for (int tx = tx0; tx <= tx1; tx++) for (int ty = ty0; ty <= ty1; ty++) {
		auto it = clGrid.find(((long long)tx << 32) ^ (unsigned)ty);
		if (it != clGrid.end() && clBlocks[(size_t)it->second].color == e.d.flags && !clBlocks[(size_t)it->second].removed) hit.push_back(it->second);
	}
	std::sort(hit.begin(), hit.end());
	for (int i : hit) { const ClBlock &b = clBlocks[(size_t)i]; drawSub(b.sub, floorf((float)b.x - cx), floorf((float)b.y + b.floatTarget - cy), 0, 0); }
}

// ---- ClutterAbsorbEffect
struct ClFly { int sub = -1; float x = 0, y = 0, scale = 1.f; bool removed = false; Coro co; };
static std::deque<ClFly> clFlies;       // the effect's Image + Coroutine components, in the order they were added
static std::vector<int> clCabinets;     // Tracker.GetEntities<ClutterCabinet>() when the effect was added
static bool clEffectOn = false; static int clEffectFrame = -1;
static DotNetRandom clRnd;
static Coro clCloseCo, clAbsorbCo;      // CloseCabinetsRoutine (the effect's) / the tail of ClutterSwitch.AbsorbRoutine (the switch's)

static Coro clFlyRoutine(ClFly *img, bool shake, float delay) { // FlyClutterRoutine
	co_await waitSeconds(delay);
	int cabinet = clCabinets[(size_t)clRnd.next((int)clCabinets.size())]; // Calc.Random.Choose(cabinets)
	float vx = ents[(size_t)cabinet].fx + 8.f, vy = ents[(size_t)cabinet].fy + 8.f; // cabinet.Position + (8, 8)
	float fromX = img->x, fromY = img->y;
	float v2x = vx + (float)(clRnd.next(16) - 8); float v2y = vy + (float)(clRnd.next(4) - 2);
	float dx = v2x - fromX, dy = v2y - fromY, num = sqrtf(dx * dx + dy * dy);
	float nx = 0.f, ny = 0.f; if (dx != 0.f || dy != 0.f) { nx = dx / num; ny = dy / num; } // SafeNormalize
	float k = num / 4.f + clRnd.nextFloat(40.f); float sgnv = clRnd.nextFloat() < 0.5f ? -1.f : 1.f; // (!Chance(0.5)) ? 1 : -1
	float v5x = -ny * k * sgnv, v5y = nx * k * sgnv;
	float ctlX = (v2x + fromX) / 2.f + v5x, ctlY = (v2y + fromY) / 2.f + v5y; // SimpleCurve(from, val2, (val2 + from) / 2 + val5)
	if (shake) for (float time = 0.25f; time > 0.f; time -= DT) {
		img->x = fromX + (float)clRnd.next(3) - 1.f;
		img->y = fromY + (float)clRnd.next(3) - 1.f;
		co_await waitFrame();
	}
	for (float time = 0.f; time < 1.f; time += DT) {
		float t = easeCubeInOut(time), u = 1.f - t; // SimpleCurve.GetPoint
		img->x = u * u * fromX + 2.f * u * t * ctlX + t * t * v2x; img->y = u * u * fromY + 2.f * u * t * ctlY + t * t * v2y;
		img->scale = easeCubeInOut(1.f - time * 0.5f);
		if (time > 0.5f && !ents[(size_t)cabinet].flag) cabOpen(cabinet);
		if (sceneOnInterval(0.25f)) pEmit(PS_FG, PT_ClutterSwitch_P_ClutterFly, img->x, img->y);
		co_await waitFrame();
	}
	img->removed = true; // Remove(img)
}
static void clFlyClutter(float x, float y, int sub, bool shake, float delay) { // FlyClutter (the Image is centred on its origin)
	clFlies.emplace_back(); ClFly &f = clFlies.back(); f.sub = sub; f.x = x; f.y = y;
	f.co.start(clFlyRoutine(&f, shake, delay)); // Coroutine { RemoveOnComplete }: first step on the effect's next update
}
static Coro clCloseRoutine() { // CloseCabinetsRoutine
	std::vector<int> cab = clCabinets;
	std::stable_sort(cab.begin(), cab.end(), [](int a, int b) { const Ent &p = ents[(size_t)a], &q = ents[(size_t)b]; return fabsf(p.fy - q.fy) < 24.f ? p.fx < q.fx : p.fy < q.fy; });
	int i = 0;
	for (int c : cab) { cabClose(c); if (i++ % 3 == 0) co_await waitSeconds(0.1f); }
}
static Coro clAbsorbTail(int color, float tx, float ty) { // ClutterSwitch.AbsorbRoutine after the absorb: the 25 x 5 extra pieces, then CloseCabinets
	co_await waitSeconds(1.5f);
	static const char *cn[3] = {"red", "green", "yellow"};
	std::vector<int> images;
	for (int n = 0; n < 100; n++) { char nm[64]; snprintf(nm, sizeof nm, "objects/resortclutter/%s_%02d", cn[color], n); int s = findSub(nm); if (s >= 0) images.push_back(s); }
	for (int i = 0; i < 25; i++) {
		for (int n = 0; n < 5; n++) {
			float a = clRnd.nextFloat((float)M_PI * 2.f);
			float px = tx + cosf(a) * 320.f, py = ty + sinf(a) * 320.f; // target + Calc.AngleToVector(angle, 320)
			if (!images.empty()) clFlyClutter(px, py, images[(size_t)clRnd.next((int)images.size())], false, 0.f);
		}
		levelShake(0.3f); // Level.Shake()
		co_await waitSeconds(0.05f);
	}
	co_await waitSeconds(1.5f);
	clCloseCo.start(clCloseRoutine()); // effect.CloseCabinets()
	co_await waitSeconds(0.2f);
	co_await waitSeconds(0.3f);
}
// AbsorbRoutine darkens the room: Tween(SineInOut, 2 s) Lighting.Alpha -> 0.05, then an Alarm(3 s) starts Tween(SineInOut, 2 s) back to the
// ambient level. Both are components added mid-update, so their first tick is the next frame. (The light radius tween of that second
// tween goes from 24/48 to 24/48: BePressed already set them.)
static float clLgStart = 0.f, clLgT1 = -1.f, clLgAlarm = -1.f, clLgT2 = -1.f; static int clLgFrame = -1;
static void clLightTick() {
	if (clLgFrame == frameCounter) return; // added this frame
	auto tween = [](float &left, float from, float to) { left -= DT; float p = 1.f - fmaxf(0.f, left) / 2.f; lightAlpha = from + (to - from) * easeSineInOut(p); if (left <= 0.f) left = -1.f; };
	if (clLgT1 > 0.f) tween(clLgT1, clLgStart, 0.05f);
	if (clLgT2 > 0.f) tween(clLgT2, 0.05f, baseLight() + lightAdd);
	if (clLgAlarm > 0.f) { clLgAlarm -= DT; if (clLgAlarm <= 0.f) { clLgAlarm = -1.f; clLgT2 = 2.f; clLgFrame = frameCounter; } }
}
void clutterAbsorbStart(int color, float tx, float ty) { // AbsorbRoutine: new ClutterAbsorbEffect, every ClutterBlock of the colour Absorb(effect)
	{ int pr = sessAudio.Music.Progress() + 1; sessAudio.Music.SetProgress(pr); sessAudio.Apply(); } // Session.Audio.Music.Progress++; Apply()
	lightAdd -= 0.05f; clLgStart = lightAlpha; clLgT1 = 2.f; clLgAlarm = 3.f; clLgT2 = -1.f; clLgFrame = frameCounter;
	clFlies.clear(); clCabinets.clear(); clCloseCo = Coro(); clEffectOn = true;
	clRnd.init(frameCounter * 7919 + color * 131 + 17);
	for (size_t i = 0; i < ents.size(); i++) if (ents[i].type == E_CABINET && !ents[i].removed) clCabinets.push_back((int)i);
	if (clCabinets.empty()) { clEffectOn = false; return; }
	for (ClBlock &b : clBlocks) if (!b.removed && b.color == color) { // ClutterBlock.Absorb
		float delay = clRnd.nextFloat(0.5f);
		clFlyClutter((float)b.x + (float)b.w * 0.5f, (float)b.y + (float)b.h * 0.5f + b.floatTarget, b.sub, true, delay);
		b.removed = true; // Scene.Remove(this)
	}
	clAbsorbCo.start(clAbsorbTail(color, tx, ty)); clAbsorbCo.update(); // the routine continues in the same MoveNext: yield return 1.5f
	clEffectFrame = frameCounter; // the effect entity is added at the end of this frame: its first Update is the next one
}
void clutterSwitchTick() { if (clAbsorbCo.active) clAbsorbCo.update(); clLightTick(); } // the AbsorbRoutine Coroutine of the switch
void clutterAbsorbUpdate() { // ClutterAbsorbEffect.Update: its components (images, their coroutines, CloseCabinets)
	if (!clEffectOn || clEffectFrame == frameCounter) return;
	for (size_t i = 0; i < clFlies.size(); i++) { ClFly &f = clFlies[i]; if (!f.removed && f.co.active) f.co.update(); }
	if (clCloseCo.active) clCloseCo.update();
}
void clutterAbsorbRender(float cx, float cy) { // the Images (CenterOrigin, Scale)
	if (!clEffectOn) return;
	for (const ClFly &f : clFlies) {
		if (f.removed || f.sub < 0) continue;
		const Sub &u = subs[(size_t)f.sub];
		drawSub(f.sub, floorf(f.x - cx), floorf(f.y - cy), u.w / 2.f, u.h / 2.f, f.scale, f.scale);
	}
}
void clutterRoomCleared() { clLgT1 = clLgAlarm = clLgT2 = -1.f; clFlies.clear(); clCabinets.clear(); clCloseCo = Coro(); clAbsorbCo = Coro(); clEffectOn = false; clBlocks.clear(); clGrid.clear(); }
