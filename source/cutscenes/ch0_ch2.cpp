// cutscenes/ch0_ch2.cpp - cutscenes: prologue, Forsaken City, Old Site (CS00_*, CS01_*, CS02_*, NPC00..02).
// See CUTSCENES.md for the framework (cutscenes/runtime.cpp). Included after objects.cpp.
// Ported here: NPC00_Granny + CS00_Granny (the 0-Intro house). CS00_Ending (the dashing-tutorial bird's ending) is further down.
// Level.ZoomTo/ZoomAcross/ZoomBack keep their durations but do not zoom the view (no zoom in the renderer); Hahaha (the laugh text)
// and GrannyLaughSfx are presentation/audio only and are not drawn.
#include "game_internal.h"

// ------------------------------------------------------------------ Level.Shake (Level.cs Update/Render): the camera offset is presentation only
float lvShakeTimer = 0, lvShakeClock = 0; int lvShakeX = 0, lvShakeY = 0; static DotNetRandom lvShakeRnd; static bool lvShakeInit = false;
static float lvShakeDirX = 0, lvShakeDirY = 0; static int lvShakeLast = 0;                              // shakeDirection / lastDirectionalShake
void levelShake(float time) { if (settings.ScreenShake == 0) return; lvShakeDirX = lvShakeDirY = 0; lvShakeTimer = fmaxf(lvShakeTimer, time); } // Level.Shake (Settings.ScreenShake != Off)
void levelDirectionalShake(float dx, float dy, float time) { // Level.DirectionalShake: dir.SafeNormalize()
	if (settings.ScreenShake == 0) return;
	float l = sqrtf(dx * dx + dy * dy); lvShakeDirX = l > 0.f ? dx / l : 0.f; lvShakeDirY = l > 0.f ? dy / l : 0.f; lvShakeLast = 0; lvShakeTimer = fmaxf(lvShakeTimer, time);
}
static void levelStopShake() { lvShakeTimer = 0; lvShakeX = lvShakeY = 0; }                               // Level.StopShake
void levelShakeTick() { // Level.Update: OnRawInterval(0.04) re-rolls the vector, the timer runs on RawDeltaTime
	if (!lvShakeInit) { lvShakeRnd.init(7919); lvShakeInit = true; }
	if (lvShakeTimer > 0.f) {
		lvShakeClock += RAW_DT;
		if (lvShakeClock >= 0.04f) {
			lvShakeClock -= 0.04f;
			int n = (int)ceilf(lvShakeTimer * 10.f);
			if (lvShakeDirX == 0.f && lvShakeDirY == 0.f) { lvShakeX = -n + lvShakeRnd.next(n * 2 + 1); lvShakeY = -n + lvShakeRnd.next(n * 2 + 1); }
			else { lvShakeLast = lvShakeLast == 0 ? 1 : -lvShakeLast; lvShakeX = (int)(-lvShakeDirX * (float)lvShakeLast * (float)n); lvShakeY = (int)(-lvShakeDirY * (float)lvShakeLast * (float)n); } // ShakeVector = -shakeDirection * lastDirectionalShake * n
		}
		if (settings.ScreenShake == 1) { lvShakeX = (lvShakeX > 0) - (lvShakeX < 0); lvShakeY = (lvShakeY > 0) - (lvShakeY < 0); } // Half: ShakeVector = (Sign(X), Sign(Y))
		lvShakeTimer -= RAW_DT * (settings.ScreenShake == 1 ? 1.5f : 1.f);
	} else { lvShakeX = lvShakeY = 0; lvShakeClock = 0; }
}

// ------------------------------------------------------------------ Bridge / BridgeTile (Celeste/Bridge.cs, BridgeTile.cs): the 0-Intro collapsing bridge
// Ent E_BRIDGE: d.x/d.y/d.w = Position/Width, d.tiles = node (x, y) int16 pairs (absolute: nodes[0].X = gapStartX, nodes[1].X = gapEndX).
// Ent E_BRIDGETILE (a JumpThru): counter = source x in scenery/bridge, w = tile width, timer = shakeTimer, speed = speedY, at = colorLerp,
//   flag = Fallen, d.nx/d.ny = shakeOffset, fx..cy = the four images' rotation and len..timer2 their Y offsets (16 px tiles are stacked images).
std::vector<int> brTiles;                // the bridge's not-yet-fallen tiles, front to back (List<BridgeTile> tiles)
DotNetRandom brFallRnd; static bool brFallInit = false;
static float brRange(float a, float b) { if (!brFallInit) { brFallRnd.init(24593); brFallInit = true; } return a + (float)brFallRnd.nextDouble() * (b - a); } // Calc.Random.Range
static int brSub = -2;
static int brTileShake() { if (!brFallInit) { brFallRnd.init(24593); brFallInit = true; } return brFallRnd.next(3) - 1; } // Calc.Random.ShakeVector component
static void brTileFall(int ti, float timer = 0.2f) { Ent &t = ents[(size_t)ti]; if (!t.flag) { t.flag = true; t.timer = timer; } } // BridgeTile.Fall
static void introCarSpawn(); static void hahaSpawn();  void bridgeSpawn() { // Bridge.Added: the tiles (Calc.PushRandom(1): the size pick is a fixed-seed sequence)
	brTiles.clear(); introCarSpawn(); hahaSpawn();
	for (size_t bi = 0, n = ents.size(); bi < n; bi++) {
		if (ents[bi].type != E_BRIDGE) continue;
		ents[bi].collidable = false;
		const EntData bd = ents[bi].d; const int bRoom = ents[bi].roomIdx, bEnt = ents[bi].entIdx; // copies: ents grows below
		if (bd.tiles.size() < 4) continue;
		int gapStart = (int16_t)bd.tiles[0], gapEnd = (int16_t)bd.tiles[2];
		static const int sx[11] = {0, 16, 24, 32, 40, 48, 56, 64, 72, 80, 96}, sw[11] = {16, 8, 8, 8, 8, 8, 8, 8, 8, 16, 8};
		DotNetRandom rnd; rnd.init(1);
		int px = bd.x, idx = 0;
		while (px < bd.x + bd.w) {
			int k = (idx < 2 || idx > 7) ? idx : 2 + rnd.next(6);
			if (px < gapStart || px >= gapEnd) {
				Ent t{}; t.type = E_BRIDGETILE; t.d.type = E_BRIDGETILE; t.x = px; t.y = bd.y; t.w = sw[k]; t.h = 5; t.d.x = t.x; t.d.y = t.y; t.d.w = t.w; t.d.h = 5;
				t.counter = sx[k]; t.collidable = true; t.roomIdx = bRoom; t.entIdx = bEnt + 60000 + (int)ents.size();
				ents.push_back(t); brTiles.push_back((int)ents.size() - 1);
			}
			px += sw[k]; idx = (idx + 1) % 11;
		}
	}
}
static int icBody = -2, icWheels = -2, icPave = -2, icBarrier = -2;
static void introCarSpawn() { // IntroCar.Added: wheels + (Area 0) IntroPavement and the IntroCarBarrier; the car's two Hitboxes act as JumpThrus
	for (size_t ci = 0, n = ents.size(); ci < n; ci++) {
		if (ents[ci].type != E_INTROCAR) continue;
		int cx = ents[ci].d.x, cy = ents[ci].d.y;
		const int hb[2][4] = {{-15, -17, 25, 4}, {8, -11, 19, 4}}; // Hitbox(25, 4, -15, -17), Hitbox(19, 4, 8, -11)
		for (int k = 0; k < 2; k++) {
			Ent t{}; t.type = E_CARPART; t.d.type = E_CARPART; t.x = cx + hb[k][0]; t.y = cy + hb[k][1]; t.w = hb[k][2]; t.h = hb[k][3];
			t.d.x = t.x; t.d.y = t.y; t.d.w = t.w; t.d.h = t.h; t.collidable = true; t.roomIdx = ents[ci].roomIdx; t.entIdx = ents[ci].entIdx + 61000 + k;
			ents.push_back(t); if (k == 0) ents[ci].counter = (int)ents.size() - 1; else ents[ci].tw = (int)ents.size() - 1;
		}
		Ent pv{}; pv.type = E_PAVEMENT; pv.d.type = E_PAVEMENT; pv.x = map.rooms[curRoom].left(); pv.y = cy; pv.w = cx - map.rooms[curRoom].left() - 48; pv.h = 8; // IntroPavement(Left, car.Y, X - Left - 48)
		pv.d.x = pv.x; pv.d.y = pv.y; pv.d.w = pv.w; pv.d.h = 8; pv.roomIdx = ents[ci].roomIdx; pv.entIdx = ents[ci].entIdx + 61002;
		if (pv.w > 0) ents.push_back(pv);
	}
}
void introCarUpdate(int i) { // IntroCar.Update
	Ent &c = ents[(size_t)i];
	if (c.counter <= 0 || c.tw <= 0) return;
	bool rider = playerRidingJumpThru(ents[(size_t)c.counter]) || playerRidingJumpThru(ents[(size_t)c.tw]); // HasRider
	auto moveV = [&](float amt) { // Platform.MoveV: remainder + MoveVExact on the car and both hitboxes (the riders are carried)
		c.remY += amt; int n = roundEven(c.remY);
		if (n) { c.remY -= n; jumpThruMoveVExact(c.counter, n); jumpThruMoveVExact(c.tw, n); ents[(size_t)i].y += n; }
	};
	if (c.y > c.startY && (!rider || c.y > c.startY + 1)) moveV(-10.f * DT);
	if (ents[(size_t)i].y <= ents[(size_t)i].startY && !ents[(size_t)i].flag && rider) moveV(2.f);
	if (ents[(size_t)i].flag && !rider) Audio::Play("event:/game/00_prologue/car_up", (float)ents[(size_t)i].x, (float)ents[(size_t)i].y);
	ents[(size_t)i].flag = rider; // didHaveRider (GetLandSoundIndex's car_down sfx is not hooked)
}
void introCarDraw(const Ent &c, float cx, float cy, bool front) { // body Image (depth 1, JustifyOrigin bottom-center), wheels (depth 3), IntroCarBarrier (white, depth -10)
	if (icBody == -2) { icBody = findSub("scenery/car/body"); icWheels = findSub("scenery/car/wheels"); icBarrier = findSub("scenery/car/barrier"); }
	if (!front) {
		if (icWheels >= 0) drawSub(icWheels, floorf((float)c.d.x - cx), floorf((float)c.d.y - cy), subs[icWheels].w / 2.f, (float)subs[icWheels].h);
		if (icBody >= 0) drawSub(icBody, floorf((float)c.x - cx), floorf((float)c.y - cy), subs[icBody].w / 2.f, (float)subs[icBody].h);
	} else if (icBarrier >= 0) drawSub(icBarrier, floorf((float)c.d.x + 32.f - cx), floorf((float)c.d.y - cy), 0, (float)subs[icBarrier].h); // the DarkGray barrier (depth 5) needs a multiplied tint: not drawn
}
void pavementDraw(const Ent &e, float cx, float cy, bool front) { // IntroPavement.Awake: columns of scenery/car/pavement (random 0/1, then 2 and 3 at the end)
	if (!front) return;
	if (icPave == -2) icPave = findSub("scenery/car/pavement");
	if (icPave < 0) return;
	int cols = e.w / 8; DotNetRandom rnd; rnd.init(e.x * 31 + e.y);
	for (int i = 0; i < cols; i++) {
		int n = (i >= cols - 2) ? (i != cols - 2 ? 3 : 2) : rnd.next(2);
		drawSubRect(icPave, n * 8, 0, 8, 8, floorf((float)e.x + (float)(i * 8) - cx), floorf((float)e.y - cy));
	}
}
static SoundSource brCollapseSfx; // Bridge.collapseSfx: the bridge_rumble_loop
void bridgeStopCollapseLoop() { brCollapseSfx.Stop(); } // Bridge.StopCollapseLoop (also the room / scene going away)
void bridgeUpdate(int i) { // Bridge.Update
	Ent &b = ents[(size_t)i]; Player &p = player;
	bool pl = !p.dead;
	if (!pl) brCollapseSfx.Stop(); // no / dead player
	if (!b.flag) { // !canCollapse
		if (pl && p.x >= b.d.x + 112) {
			Audio::SetMusic("event:/music/lvl0/bridge");
			brCollapseSfx.Play("event:/game/00_prologue/bridge_rumble_loop");
			b.flag = true; b.counter = 3; // canCollapse; bit0 = canEndCollapseA, bit1 = canEndCollapseB
			for (int k = 0; k < 11 && !brTiles.empty(); k++) { brTileFall(brTiles[0], brRange(0.1f, 0.5f)); brTiles.erase(brTiles.begin()); }
		}
	} else if (!brTiles.empty()) {
		if (!pl) return;
		bool endA = b.counter & 1, endB = b.counter & 2;
		if (endA && p.x > b.d.x + b.d.w - 216) {
			b.counter &= ~1;
			for (int k = 0; k < 5; k++) { size_t at = brTiles.size() - 8; brTileFall(brTiles[at], brRange(0.1f, 0.5f)); brTiles.erase(brTiles.begin() + (long)at); }
		} else if (endB && p.x > b.d.x + b.d.w - 104) {
			b.counter &= ~2;
			for (int k = 0; k < 7; k++) { if (brTiles.empty()) break; brTileFall(brTiles.back(), brRange(0.1f, 0.3f)); brTiles.pop_back(); }
		} else if (b.timer > 0.f) {
			b.timer -= DT;
			if (brTiles.size() >= 5 && p.x >= ents[(size_t)brTiles[4]].x) { brTileFall(brTiles[0]); brTiles.erase(brTiles.begin()); }
		} else { brTileFall(brTiles[0]); brTiles.erase(brTiles.begin()); b.timer = 0.2f; }
	} else if (!b.triggered) { b.triggered = true; brCollapseSfx.Stop(); } // ending: StopCollapseLoop
}
void mirrorShatterFx(float px, float py, const Sprite &g) { // DreamMirror / ResortMirror: half of the 8x8 cells of the glass burst with P_Shatter
	float w = 54.f, h = 29.f; if (g.shown >= 0) { w = (float)subs[g.shown].w; h = (float)subs[g.shown].h; }
	for (float a = -w / 2.f; a < w / 2.f; a += 8.f) for (float b = -h; b < 0.f; b += 8.f)
		if (prFloat() < 0.5f) pEmitNDir(PS_MID, PT_DreamMirror_P_Shatter, 2, px + a + 4.f, py + b + 4.f, 8.f, 8.f, atan2f(b, a));
}
void bridgeTileUpdate(int i) { // BridgeTile.Update
	Ent &t = ents[(size_t)i];
	if (!t.flag || t.removed) return;
	bool wide = t.w == 16;
	if (t.timer > 0.f) { // shakeTimer
		t.timer -= DT;
		t.at += DT; if (t.at >= 0.02f) { t.at -= 0.02f; t.d.nx = brTileShake(); t.d.ny = brTileShake(); }
		if (t.timer <= 0.f) {
			t.collidable = false; levelShake(0.1f);
			if (wide) { // Dust.Burst under every image below the first
				Audio::Play("event:/game/00_prologue/bridge_support_break", (float)t.x, (float)t.y);
				static const int iy[4] = {0, 24, 36, 48};
				for (int n = 1; n < 4; n++) dustBurst((float)t.x + 8.f, (float)t.y + (float)(iy[n] - 8), -PC_PI / 2.f, 8);
			}
		}
		return;
	}
	t.at = 0.f; t.d.nx = t.d.ny = 0; // colorLerp is the Gray tint: Image.Color cannot be multiplied by the port's tint
	if (wide) {
		for (int n = 0; n < 4; n++) {
			float *r = n == 0 ? &t.fx : n == 1 ? &t.fy : n == 2 ? &t.cx : &t.cy; float *y = n == 0 ? &t.len : n == 1 ? &t.pct : n == 2 ? &t.pause : &t.timer2;
			*r -= (float)((n % 2 != 0) ? 1 : -1) * DT * (float)n * 2.f; *y += (float)n * DT * 16.f;
		}
		t.speed = approach(t.speed, 120.f, 600.f * DT);
	} else t.speed = approach(t.speed, 200.f, 900.f * DT);
	t.remY += t.speed * DT; int n = roundEven(t.remY); if (n) { t.remY -= n; jumpThruMoveVExact(i, n); } // MoveV: the riders are carried
	if (t.y > 220) { t.removed = true; t.collidable = false; } // base.Top > 220: RemoveSelf
}
void bridgeTileDraw(const Ent &t, float cx, float cy, bool front) { // BridgeTile images: scenery/bridge.GetSubtexture(tileSize), JustifyOrigin top-center
	if (front || t.removed) return;
	if (brSub == -2) brSub = findSub("scenery/bridge");
	if (brSub < 0) return;
	const Sub &u = subs[brSub];
	float ox = (float)t.x - cx + (float)t.d.nx, oy = (float)t.y - cy + (float)t.d.ny;
	if (t.w == 16) {
		int y0 = 0, hh = 24;
		for (int n = 0; y0 < 52; n++) {
			int h = hh < 52 - y0 ? hh : 52 - y0;
			float rot = t.flag && t.timer <= 0.f ? (n == 0 ? t.fx : n == 1 ? t.fy : n == 2 ? t.cx : t.cy) : 0.f;
			float yo = t.flag && t.timer <= 0.f ? (n == 0 ? t.len : n == 1 ? t.pct : n == 2 ? t.pause : t.timer2) : 0.f;
			plat_draw_rot(u.page, u.x + t.counter, u.y + y0, 16, h, floorf(ox + 8.f), floorf(oy + (float)(y0 - 8) + yo), 8.f, 0.f, 1.f, 1.f, rot, 0);
			y0 += hh; hh = 12; drawCalls++;
		}
	} else {
		plat_draw(u.page, u.x + t.counter, u.y, 8, 52, floorf(ox), floorf(oy - 8.f), 0, 0, 1, 1, 0); drawCalls++;
	}
}

// ------------------------------------------------------------------ IntroCrusher (Celeste/IntroCrusher.cs): the first falling block of the prologue (0-Intro room 0)
// Ent: counter 99 = already fallen, timer = the shake wait, at = the fall's lerp, len/cx/fx/fy = the Shaker (remaining, interval, offset); start = startX/startY, end = d.nx/d.ny.
void introCrusherUpdate(int i) {
	if (ents[(size_t)i].len > 0.f) { // Shaker.Update (Interval 0.05, RemoveOnFinish)
		Ent &s = ents[(size_t)i]; s.len -= DT; s.cx -= DT;
		if (s.cx <= 0.f) { s.cx = 0.05f; s.fx = (float)brTileShake(); s.fy = (float)brTileShake(); }
		if (s.len <= 0.f) { s.fx = s.fy = 0.f; s.len = 0.f; }
	}
	if (ents[(size_t)i].counter == 99) return;
	CO_BEGIN(ents[(size_t)i].co)
	for (;;) { // do { yield return null; } while (player == null || X < base.X + 30 || X > base.Right + 8)
		YIELD(ents[(size_t)i].co, 1);
		if (!player.dead && player.x >= ents[(size_t)i].x + 30 && player.x <= ents[(size_t)i].r() + 8) break;
	}
	Audio::Play("event:/game/00_prologue/fallblock_first_shake", (float)ents[(size_t)i].x, (float)ents[(size_t)i].y); // shakingSfx (a loop in the game; one shot here)
	ents[(size_t)i].timer = 1.2f; ents[(size_t)i].len = 1.2f; ents[(size_t)i].cx = 0.f; // Shaker(time 1.2)
	while (ents[(size_t)i].timer > 0.f) {
		if (!player.dead && (player.x >= ents[(size_t)i].x + ents[(size_t)i].w - 8 || player.x < ents[(size_t)i].x + 28)) { ents[(size_t)i].len = 0.f; ents[(size_t)i].fx = ents[(size_t)i].fy = 0.f; break; } // shaker.RemoveSelf
		YIELD(ents[(size_t)i].co, 2);
		ents[(size_t)i].timer -= DT;
	}
	for (int n = 2; n < ents[(size_t)i].w; n += 4) { // the dust off the top edge before it falls
		pEmitNDir(PS_MID, PT_FallingBlock_P_FallDustA, 2, (float)(ents[(size_t)i].x + n), (float)ents[(size_t)i].y, 4.f, 4.f, PC_PI / 2.f);
		pEmitN(PS_MID, PT_FallingBlock_P_FallDustB, 2, (float)(ents[(size_t)i].x + n), (float)ents[(size_t)i].y, 4.f, 4.f);
	}
	ents[(size_t)i].at = 0.f;
	do {
		YIELD(ents[(size_t)i].co, 3);
		ents[(size_t)i].at = approach(ents[(size_t)i].at, 1.f, 2.f * DT);
		{ float t = easeCubeIn(ents[(size_t)i].at); solidMoveTo(i, (float)ents[(size_t)i].startX + ((float)ents[(size_t)i].d.nx - (float)ents[(size_t)i].startX) * t, (float)ents[(size_t)i].startY + ((float)ents[(size_t)i].d.ny - (float)ents[(size_t)i].startY) * t); }
	} while (ents[(size_t)i].at < 1.f);
	Audio::Play("event:/game/00_prologue/fallblock_first_impact", (float)ents[(size_t)i].x, (float)ents[(size_t)i].y);
	levelShake(); // Level.Shake()
	for (int n = 0; n <= ents[(size_t)i].w; n += 4) { // the landing dust along the bottom edge
		pEmitNDir(PS_FG, PT_FallingBlock_P_FallDustA, 1, (float)(ents[(size_t)i].x + n), (float)ents[(size_t)i].b(), 4.f, 4.f, -PC_PI / 2.f);
		pEmitNDir(PS_FG, PT_FallingBlock_P_LandDust, 1, (float)(ents[(size_t)i].x + n), (float)ents[(size_t)i].b(), 4.f, 4.f, (float)n < (float)ents[(size_t)i].w / 2.f ? PC_PI : 0.f);
	}
	ents[(size_t)i].len = 0.25f; ents[(size_t)i].cx = 0.f; // Shaker(0.25)
	ents[(size_t)i].counter = 99;
	CO_END(ents[(size_t)i].co)
}

// ------------------------------------------------------------------ Hahaha (Celeste/Hahaha.cs): the granny's "ha ha ha" text sprites, rising from her laugh
 // Sprite "normal": ha frames 0,1,0,1,0,1,0,1,2..9 at 0.15 s (16 frames = 2.4 s)
std::deque<Haha> hahas; static int g00Haha = -1; static int hahaSubs[10]; static bool hahaSubsInit = false;
Haha &hahaAdd(float x, float y, const char *ifSet, bool sfx, float sx, float sy) { // new Hahaha(position, ifSet, triggerLaughSfx, origin); Added: disabled unless the flag is set
	hahas.emplace_back(); Haha &h = hahas.back(); h.x = x; h.y = y; h.ifSet = ifSet; h.autoSfx = sfx; h.sfxX = sx; h.sfxY = sy;
	if (!h.ifSet.empty() && !csHasFlag(h.ifSet.c_str())) h.setEnabled(false);
	return h;
}
std::vector<std::pair<int, std::string>> hahaFollow; // (Haha index, actor tag): Hahaha.Enabled = the NPC's Sprite plays "laugh" (NPC04_Granny, ...)
static void hahaSpawn() { // Hahaha entities of the room (the room owns them)
	hahas.clear(); g00Haha = -1; hahaFollow.clear();
	for (size_t hi = 0, n = ents.size(); hi < n; hi++) if (ents[hi].type == E_HAHAHA) hahaAdd((float)ents[hi].d.x, (float)ents[hi].d.y, "granny", true, (float)ents[hi].d.nx, (float)ents[hi].d.ny); // data.Position, ifset, triggerLaughSfx, node[0]
}
static void ceTick();
void hahaUpdateAll() { // Hahaha.Update (+ NPC00_Granny.Update: Hahaha.Enabled = Sprite.CurrentAnimationID == "laugh")
	if (g00Haha >= 0 && g00Haha < (int)hahas.size()) { Actor *ga = actorFind("granny00"); hahas[(size_t)g00Haha].setEnabled(ga && ga->spr.currentId == "laugh"); }
	for (auto &hf : hahaFollow) if (hf.first >= 0 && hf.first < (int)hahas.size()) { Actor *ga = actorFind(hf.second.c_str()); hahas[(size_t)hf.first].setEnabled(ga && ga->spr.currentId == "laugh"); }
	ceTick();
	for (Haha &h : hahas) {
		if (h.enabled) {
			h.timer -= DT;
			if (h.timer <= 0.f) { h.has.emplace_back(); h.counter++; if (h.counter >= 3) { h.counter = 0; h.timer = 1.5f; } else h.timer = 0.6f; }
			if (h.autoSfx) { h.sfxClock += DT; if (h.sfxClock >= 0.4f) { h.sfxClock -= 0.4f; Audio::Play("event:/char/granny/laugh_oneha", h.sfxX, h.sfxY); } } // Scene.OnInterval(0.4)
		}
		for (int i = (int)h.has.size() - 1; i >= 0; i--) {
			if (h.has[(size_t)i].percent > 1.f) h.has.erase(h.has.begin() + i);
			else { h.has[(size_t)i].animTimer += DT; h.has[(size_t)i].percent += DT / h.has[(size_t)i].duration; }
		}
		if (!h.enabled && !h.ifSet.empty() && csHasFlag(h.ifSet.c_str())) h.setEnabled(true);
	}
}
void hahaRender(float cx, float cy) {
	if (hahas.empty()) return;
	if (!hahaSubsInit) { hahaSubsInit = true; for (int i = 0; i < 10; i++) { char n[40]; snprintf(n, sizeof n, "characters/oldlady/ha%02d", i); hahaSubs[i] = findSub(n); } }
	static const int seq[16] = {0, 1, 0, 1, 0, 1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
	for (const Haha &h : hahas) for (const HahaSprite &s : h.has) {
		int f = (int)(s.animTimer / 0.15f); if (f > 15) f = 15;
		int sub = hahaSubs[seq[f]]; if (sub < 0) continue;
		float px = h.x + s.percent * 60.f, py = h.y + (-10.f + (float)(0.0 - sin((double)s.percent * 13.0)) * 4.f + s.percent * -16.f);
		drawSub(sub, floorf(px - cx), floorf(py - cy), subs[sub].w / 2.f, subs[sub].h / 2.f); // Sprite.JustifyOrigin(0.5, 0.5)
	}
}

// ------------------------------------------------------------------ CS00_Ending (Celeste/CS00_Ending.cs) + PrologueEndingText
// The prologue's closing cutscene: the bridge has collapsed, the bird returns with the dash tutorial, Madeline dashes up the ledge, then the camera
// rises through the snow while "You can do this." fades in, and the chapter completes 3 s after the cutscene ends (EndingCutsceneDelay).
// Not modelled: the music cue (Audio.CurrentMusicEventInstance.triggerCue),
// the SpeedrunTimerDisplay.CompleteTimer.
PeText peText; static float ceDelay = -1.f; static int ceBird = -1; static bool ceKeyOffed = false;
static void peTextBegin(bool instant) { // PrologueEndingText ctor: FancyText.Parse(Dialog.Clean("CH0_END")) + Routine(instant)
	peText = PeText(); peText.active = true; peText.text = textCodepoints(dialogClean("CH0_END")); peText.fade.assign(peText.text.size(), instant ? 1.f : 0.f);
	peText.wait = instant ? 0.f : 4.f; peText.idx = instant ? peText.text.size() : 0;
}
void peTextClear() { peText.active = false; }
void levelScenePersistClear() { peText.active = false; delete lvlSnow; lvlSnow = nullptr; mini.active = false; mini.closing = false; } // a new Level scene: its entities (ending text, HiresSnow, MiniTextbox) are gone // the ending text is an entity of the Level scene: it leaves with it (AreaComplete / a new Level)
static void peTextUpdate() { // Routine: yield 4 s, then each Char.Fade += DeltaTime * 20 in turn
	if (!peText.active || peText.idx >= peText.text.size()) return;
	if (peText.wait > 0.f) { peText.wait -= DT; return; }
	peText.fade[peText.idx] += DT * 20.f;
	if (peText.fade[peText.idx] >= 1.f) { peText.fade[peText.idx] = 1.f; peText.idx++; }
}
void peTextRender() { // text.Draw(Position, (0.5, 0.5), One, 1): the HUD layer at 1/6 of the 1920x1080 layout, one glyph per Char with its Fade as alpha
	if (!peText.active) return;
	const float S = 1.0f / 6.0f; float w = 0.f;
	for (uint32_t c : peText.text) { const Glyph *g = glyphFor(c); if (g) w += (float)g->xadv; }
	float x = peText.px - w * 0.5f, y = peText.py - (float)fontLine * 0.5f;
	for (size_t i = 0; i < peText.text.size(); i++) {
		const Glyph *g = glyphFor(peText.text[i]); if (!g) continue;
		float a = peText.fade[i]; if (a > 0.f && g->w && g->h) { uint32_t col = 0xFFFFFF00u | (uint32_t)(fminf(a, 1.f) * 255.f); drawCalls++; drawGlyph(g, floorf(x + (float)g->xo) * S, floorf(y + (float)g->yo) * S, S, S, 0, col); }
		x += (float)g->xadv;
	}
}
static Coro ceWaitFor(float time) { for (float t = 0.f; t < time; t += RAW_DT) co_await waitFrame(); } // WaitFor: RawDeltaTime
static Coro cs00Ending() {
	Player &p = player; int bi = ceBird;
	while (timeRate > 0.f) { // Engine.TimeRate -= RawDeltaTime * 2 (bridge.StopCollapseLoop below 0.5, level.StopShake, rumble stop)
		co_await waitFrame();
		if (timeRate < 0.5f) bridgeStopCollapseLoop();
		levelStopShake();
		timeRate -= RAW_DT * 2.f;
	}
	timeRate = 0.f;
	p.setState(StDummy); p.facing = 1;
	co_await sub(ceWaitFor(1.f));
	Audio::Play("event:/game/general/bird_in", BN(bi).fx, BN(bi).fy);
	bnpOf(bi).facing = -1; bnpOf(bi).spr.play("fall");
	{ float percent = 0.f, fx = BN(bi).fx, fy = BN(bi).fy, tx = (float)BN(bi).startX, ty = (float)BN(bi).startY;
	  while (percent < 1.f) {
		float e = easeQuadOut(percent);
		BN(bi).fx = fx + (tx - fx) * e; BN(bi).fy = fy + (ty - fy) * e;
		if (percent > 0.5f) bnpOf(bi).spr.play("fly");
		percent += RAW_DT * 0.5f;
		co_await waitFrame();
	  }
	  BN(bi).fx = tx; BN(bi).fy = ty; }
	Audio::Play("event:/game/general/bird_land_dirt", BN(bi).fx, BN(bi).fy);
	dustBurst(BN(bi).fx, BN(bi).fy, -PC_PI / 2.f, 12); // Dust.Burst(Position, -PI / 2, 12)
	bnpOf(bi).spr.play("idle");
	co_await sub(ceWaitFor(0.5f));
	bnpOf(bi).spr.play("peck");
	co_await sub(ceWaitFor(1.1f));
	co_await sub(bnpShowTutorial(bi, spDash(bi), true)); // BirdTutorialGui("tutorial_dash", (1, -1), "+", Dash)
	for (;;) { // aimVector.X > 0 && aimVector.Y < 0 && Input.Dash.Pressed
		if (input.moveX > 0 && input.moveY < 0 && input.dashPressed()) break;
		co_await waitFrame();
	}
	p.setState(StBirdDash); p.dashes = 0; invDashes = 1; // StateMachine.State = 16; Dashes = 0; Session.Inventory.Dashes = 1
	timeRate = 1.f; ceKeyOffed = true; // Audio.CurrentMusicEventInstance.triggerCue(): the pre-rendered music has no cue
	csSideStart(bnpHideTutorial(bi));
	co_await waitSeconds(0.25f);
	csSideStart(bnpStartleAndFlyAway(bi));
	while (!p.dead && !p.onGround) co_await waitFrame();
	co_await waitSeconds(2.f);
	Audio::SetMusic("event:/music/lvl0/title_ping");
	co_await waitSeconds(2.f);
	peTextBegin(false); // Scene.Add(endingText)
	delete lvlSnow; lvlSnow = new HiresSnow(); lvlSnow->Alpha = 0.f; // level.Add(level.HiresSnow = new HiresSnow()); Alpha = 0
	csCamFree = true;
	{ float ease = 0.f, top = (float)map.rooms[curRoom].top(); Snow *bgSnow = styBg.get<Snow>(), *fgSnow = styFg.get<Snow>();
	  while (ease < 1.f) {
		ease += DT * 0.25f;
		float num = easeCubeInOut(ease);
		if (fgSnow) fgSnow->alpha -= DT * 0.5f; // Foreground / Background Snow.Alpha -= dt * 0.5
		if (bgSnow) bgSnow->alpha -= DT * 0.5f;
		lvlSnow->Alpha = approach(lvlSnow->Alpha, 1.f, DT * 0.5f);
		peText.px = 960.f; peText.py = 540.f - 1080.f * (1.f - num);
		camY = top - 3900.f * num;
		co_await waitFrame();
	  } }
}
static void cs00EndingOnEnd(bool skipped) {
	int bi = ceBird;
	if (skipped) {
		if (bi >= 0) BN(bi).visible = false;
		Player &p = player;
		p.x = 2120; p.y = 40; p.setState(StDummy); p.csPlay("tired"); p.spdX = p.spdY = 0.f; // Position (2120, 40), State 11, DummyAutoAnimate false, Sprite "tired"
		if (!lvlSnow) lvlSnow = new HiresSnow();
		lvlSnow->Alpha = 1.f;
		if (Snow *s = styBg.get<Snow>()) s->alpha = 0.f; if (Snow *s = styFg.get<Snow>()) s->alpha = 0.f; // Background / Foreground Snow.Alpha = 0
		peTextBegin(true); peText.px = 960.f; peText.py = 540.f;
		camY = (float)map.rooms[curRoom].top() - 3900.f;
		csCamFree = true;
	}
	timeRate = 1.f;
	levelPauseLock = true;
	ceDelay = 3.f; // EndingCutsceneDelay: yield return 3 s, then Level.CompleteArea(spotlightWipe: false)
}
void cs00EndingStart(int bird) { // Bridge/BirdNPC.Update: Scene.Add(new CS00_Ending(player, bird, bridge))
	ceBird = bird; ceKeyOffed = false;
	csStart("CS00_Ending", cs00Ending(), cs00EndingOnEnd);
}
static void ceTick() { // the entities of the ending: PrologueEndingText.Update, HiresSnow.Update, EndingCutsceneDelay
	peTextUpdate();
	if (lvlSnow) lvlSnow->update();
	if (ceDelay > 0.f) { ceDelay -= DT; if (ceDelay <= 0.f) { ceDelay = -1.f; completeNoSpotlight = true; levelComplete(); } }
}
void csCancelAll() { csRunning = false; csCo.cancel(); csSides.clear(); } // Level.CancelCutscene

// ------------------------------------------------------------------ NPC00_Granny / CS00_Granny
static bool g00Talking = false, g00Zooming = false;
static int g00Ent = -1; static float g00X = 0, g00EndX = 0;
static int cs0FirstEnt(int type, int flags) {
	for (Ent &e : ents) if (e.type == type && !e.removed && e.d.flags == flags) return (int)(&e - ents.data());
	return -1;
}
static Actor *g00Actor() { return actorFind("granny00"); }
static Coro g00ZoomAcrossSide() { co_await sub(csZoomAcross(210.f, 100.f, 4.f, 3.f)); g00Zooming = false; } // zoomCoroutine = Level.ZoomAcross((210, 100), 4, 3)
static Coro g00Meet() {
	co_await waitSeconds(0.25f);
	if (Actor *g = g00Actor()) g->facing = sgn((float)player.x - g00X); // Sprite.Scale.X = Math.Sign(player.X - granny.X)
	co_await sub(csPlayerWalkTo(g00X - 20.f));
	player.facing = 1;
	co_await waitSeconds(0.8f);
}
static Coro g00RunAlong() {
	co_await sub(csPlayerWalkToExact((int)g00EndX));
	co_await waitSeconds(0.8f);
	player.facing = -1;
	co_await waitSeconds(0.4f);
	if (Actor *g = g00Actor()) g->facing = 1;
	co_await sub(csZoomTo(210.f, 90.f, 2.f, 0.5f)); // Level.ZoomTo(new Vector2(210, 90), 2, 0.5)
	co_await waitSeconds(0.2f);
}
static Coro g00LaughAndAirQuotes() {
	co_await waitSeconds(0.6f);
	if (Actor *g = g00Actor()) { g->laughFirst = true; g->spr.play("laugh"); } // LaughSfx.FirstPlay = true
	co_await waitSeconds(2.f);
	if (Actor *g = g00Actor()) g->spr.play("airQuotes");
}
static Coro g00Laugh() { if (Actor *g = g00Actor()) g->laughFirst = false; co_await waitFrame(); if (Actor *g = g00Actor()) g->spr.play("laugh"); } // LaughSfx.FirstPlay = false; yield return null
static Coro g00StopLaughing() { if (Actor *g = g00Actor()) g->spr.play("idle"); co_return; }
static Coro g00OminousZoom() {
	g00Zooming = true; csSideStart(g00ZoomAcrossSide()); // zoomCoroutine = Level.ZoomAcross((210, 100), 4, 3)
	if (Actor *g = g00Actor()) g->spr.play("idle");
	co_await waitSeconds(0.2f);
}
static Coro g00PanToMaddy() {
	while (g00Zooming) co_await waitFrame();
	co_await waitSeconds(0.2f);
	co_await sub(csZoomAcross(210.f, 90.f, 2.f, 0.5f)); // Level.ZoomAcross((210, 90), 2, 0.5)
	co_await waitSeconds(0.2f);
}
std::vector<std::function<Coro()>> g00Events() {
	std::vector<std::function<Coro()>> v;
	v.push_back(g00Meet); v.push_back(g00RunAlong); v.push_back(g00LaughAndAirQuotes); v.push_back(g00Laugh); v.push_back(g00StopLaughing); v.push_back(g00OminousZoom); v.push_back(g00PanToMaddy);
	return v;
}
static Coro cs00Granny() { // CS00_Granny.Cutscene
	Player &p = player;
	csPlayerFreeze();
	if (fabsf((float)p.x - g00X) < 20.f) co_await sub(csPlayerWalkTo(g00X - 48.f));
	p.facing = 1;
	co_await waitSeconds(0.5f);
	co_await sub(csSay("CH0_GRANNY", g00Events()));
	co_await sub(csZoomBack(0.5f)); // Level.ZoomBack(0.5)
}
static void cs00GrannyOnEnd(bool) {
	if (Actor *g = g00Actor()) { g->spr.play("laugh"); g->facing = 1; } // Hahaha.Enabled = true
	player.x = (int)g00EndX; player.facing = -1; // player.Position.X = endPlayerPosition.X; Facing = Left
	csPlayerRelease();                          // StateMachine.State = 0
	csSetFlag("granny");
	g00Zooming = false; csCamRelease(); csResetZoom(); // ResetZoom
}
void cs00GrannyRoom() { // NPC00_Granny.Added: Sprite idle (laugh once the "granny" flag is set), Hahaha created disabled
	g00Talking = false; g00Zooming = false; g00Haha = -1; g00Ent = cs0FirstEnt(E_CSNPC, 19); // granny_00_house
	if (g00Ent < 0) return;
	g00X = (float)ents[g00Ent].x; g00EndX = g00X + 48.f; // endPlayerPosition = granny.Position + (48, 0)
	Actor &a = actorAdd("granny", g00X, (float)ents[g00Ent].y, "granny00");
	a.spr.play(csHasFlag("granny") ? "laugh" : "idle");
	hahaAdd(g00X + 8.f, (float)ents[g00Ent].y - 4.f, "", false, 0, 0).setEnabled(false); g00Haha = (int)hahas.size() - 1; // scene.Add(Hahaha = new Hahaha(Position + (8, -4))); Enabled = false
}
bool startCs00Granny() { // NPC00_Granny.Update
	if (g00Ent < 0 || g00Talking || csHasFlag("granny") || player.dead) return false;
	Player &p = player; const Ent &g = ents[g00Ent];
	int minX = map.rooms[curRoom].left() + 96;
	if (p.onGround && p.x >= minX && p.x <= g.x + 16 && fabsf((float)(p.y - g.y)) < 4.f && p.facing == sgn((float)(g.x - p.x))) {
		g00Talking = true;
		csStart("CS00_Granny", cs00Granny(), cs00GrannyOnEnd);
		return true;
	}
	return false;
}

// ------------------------------------------------------------------ NPC01_Theo (Forsaken City: the conversations on the way up; actor "theo01", kind theo_01_campfire = 26)
// P_YOLO is emitted.
static int t1Conv = 0;                                          // currentConversation (Session counter "theo", read in Added)
static Coro t1Yolo() { // NPC01_Theo.Yolo
	co_await sub(csZoomTo(128.f, 128.f, 2.f, 0.5f)); // Level.ZoomTo
	co_await waitSeconds(0.2f);
	Actor *t = actorFind("theo01");
	if (t) { Audio::Play("event:/char/theo/yolo_fist", t->x, t->y); t->spr.play("yolo"); }
	co_await waitSeconds(0.1f);
	levelDirectionalShake(0.f, -1.f); // Level.DirectionalShake(-Vector2.UnitY)
	if (t) pEmitN(PS_FG, PT_NPC01_Theo_P_YOLO, 6, t->x - 3.f, t->y - 24.f, 4.f, 4.f); // Level.ParticlesFG.Emit(P_YOLO, 6, Position + (-3, -24), One * 4)
	co_await waitSeconds(0.5f);
}
static Coro t1Approach48() { co_await sub(npcPlayerApproach48px("theo01")); }
std::vector<std::function<Coro()>> t1EventsA() { std::vector<std::function<Coro()>> v; v.push_back(t1Approach48); return v; }
std::vector<std::function<Coro()>> t1EventsF() { std::vector<std::function<Coro()>> v; v.push_back(t1Yolo); return v; }
static Coro t1Talk() { // NPC01_Theo.Talk
	if (t1Conv == 0) {
		co_await sub(npcPlayerApproachRightSide("theo01"));
		co_await sub(csSay("CH1_THEO_A", t1EventsA()));
	} else if (t1Conv == 1) {
		co_await sub(npcPlayerApproachRightSide("theo01"));
		co_await waitSeconds(0.2f);
		co_await sub(npcPlayerApproach("theo01", true, 48.f));
		co_await sub(csSay("CH1_THEO_B"));
	} else if (t1Conv >= 2 && t1Conv <= 4) {
		co_await sub(npcPlayerApproachRightSide("theo01", true, 48.f));
		co_await sub(csSay(t1Conv == 2 ? "CH1_THEO_C" : t1Conv == 3 ? "CH1_THEO_D" : "CH1_THEO_E"));
	} else if (t1Conv == 5) {
		co_await sub(npcPlayerApproachRightSide("theo01", true, 48.f));
		co_await sub(csSay("CH1_THEO_F", t1EventsF()));
		if (Actor *t = actorFind("theo01")) t->spr.play("yoloEnd");
		talkerRemove("theo01");
		co_await sub(csZoomBack(0.5f)); // Level.ZoomBack
	}
}
static void t1TalkEnd(bool) { // NPC01_Theo.OnTalkEnd (runs at the end of Talk and when the cutscene is skipped)
	if (t1Conv == 0) saveSetFlag("MetTheo");
	else if (t1Conv == 1) saveSetFlag("TheoKnowsName");
	else if (t1Conv == 5) { csSetFlag("theoDoneTalking"); talkerRemove("theo01"); }
	csPlayerRelease(); player.setState(StNormal); // StateMachine.Locked = false; State = 0
	sessIncCounter("theo"); t1Conv++;
	if (Actor *t = actorFind("theo01")) t->spr.play("idle");
}
void t1Room() { // NPC01_Theo ctor + Added
	int n = cs0FirstEnt(E_CSNPC, 26); // theo_01_campfire
	if (n < 0) return;
	Actor &a = actorAdd("theo", (float)ents[n].x, (float)ents[n].y, "theo01");
	a.spr.play("idle"); a.depth = 1000;
	t1Conv = sessGetCounter("theo");
	if (!csHasFlag("theoDoneTalking")) talkerAdd("theo01", -8, -8, 88, 8, [] { csStart("NPC01_Theo", t1Talk(), t1TalkEnd); });
}

// ------------------------------------------------------------------ NPC02_Theo (Old Site: the conversation at the end of the chapter; actor "theo02", kind theo_02_campfire = 27)
// Sprite.Scale.X is Actor::facing. Selfie.Render's FrozenOrPaused hiding is done (SkippingCutscene: the skip removes the photo).
static Coro t2ShowPhotos() { // NPC02_Theo.ShowPhotos
	co_await sub(npcPlayerApproach("theo02", true, 10.f));
	if (Actor *t = actorFind("theo02")) t->spr.play("getPhone");
	co_await waitSeconds(2.f);
}
static Coro t2HidePhotos() { if (Actor *t = actorFind("theo02")) t->spr.play("idle"); co_await waitSeconds(0.5f); }
static Coro t2Selfie() { // NPC02_Theo.Selfie
	co_await waitSeconds(0.5f);
	Actor *t = actorFind("theo02");
	if (t) { Audio::Play("event:/game/02_old_site/theoselfie_foley", t->x, t->y); t->facing = -t->facing; t->spr.play("takeSelfie"); }
	co_await waitSeconds(1.f);
	co_await sub(selfiePicture());
	if (Actor *u = actorFind("theo02")) u->facing = -u->facing;
}
static Coro t2SelfieFiltered() { co_await sub(selfieFilter()); }
static Coro t2Approach48() { co_await sub(npcPlayerApproach48px("theo02")); }
std::vector<std::function<Coro()>> t2EventsA() { std::vector<std::function<Coro()>> v; v.push_back(t2ShowPhotos); v.push_back(t2HidePhotos); v.push_back(t2Selfie); return v; }
std::vector<std::function<Coro()>> t2EventsAExt() { std::vector<std::function<Coro()>> v = t2EventsA(); v.push_back(t2Approach48); return v; }
std::vector<std::function<Coro()>> t2EventsB() { std::vector<std::function<Coro()>> v; v.push_back(t2SelfieFiltered); return v; }
static Coro t2Talk() { // NPC02_Theo.Talk
	int conv = sessGetCounter("theo");
	if (!saveHasFlag("MetTheo")) {
		csSetFlag("hadntMetTheoAtStart"); saveSetFlag("MetTheo");
		co_await sub(npcPlayerApproachRightSide("theo02", true, 48.f));
		co_await sub(csSay("CH2_THEO_INTRO_NEVER_MET"));
	} else if (!saveHasFlag("TheoKnowsName")) {
		csSetFlag("hadntMetTheoAtStart"); saveSetFlag("TheoKnowsName");
		co_await sub(npcPlayerApproachRightSide("theo02", true, 48.f));
		co_await sub(csSay("CH2_THEO_INTRO_NEVER_INTRODUCED"));
	} else if (conv <= 0) {
		co_await sub(npcPlayerApproachRightSide("theo02"));
		co_await waitSeconds(0.2f);
		if (csHasFlag("hadntMetTheoAtStart")) {
			co_await sub(npcPlayerApproach48px("theo02"));
			co_await sub(csSay("CH2_THEO_A", t2EventsA()));
		} else co_await sub(csSay("CH2_THEO_A_EXT", t2EventsAExt()));
	} else if (conv == 1) {
		co_await sub(npcPlayerApproachRightSide("theo02", true, 48.f));
		co_await sub(csSay("CH2_THEO_B", t2EventsB()));
	} else if (conv >= 2 && conv <= 4) {
		co_await sub(npcPlayerApproachRightSide("theo02", true, 48.f));
		co_await sub(csSay(conv == 2 ? "CH2_THEO_C" : conv == 3 ? "CH2_THEO_D" : "CH2_THEO_E"));
	}
}
static void t2TalkEnd(bool skipped) { // NPC02_Theo.OnTalkEnd
	Actor *t = actorFind("theo02");
	if (sessGetCounter("theo") == 4) { csSetFlag("theoDoneTalking"); talkerRemove("theo02"); }
	csPlayerRelease(); player.setState(StNormal);
	if (skipped && t) { player.x = (int)(t->x + 48.f); player.facing = -1; }
	if (t) t->facing = 1;
	selfieRemove();
	sessIncCounter("theo");
}
static void t2OnTalk() { // NPC02_Theo.OnTalk
	if (!saveHasFlag("MetTheo") || !saveHasFlag("TheoKnowsName")) sessSetCounter("theo", -1);
	csStart("NPC02_Theo", t2Talk(), t2TalkEnd);
}
void t2Room() { // NPC02_Theo ctor + Added
	int n = cs0FirstEnt(E_CSNPC, 27); // theo_02_campfire
	if (n < 0) return;
	Actor &a = actorAdd("theo", (float)ents[n].x, (float)ents[n].y, "theo02");
	a.spr.play("idle"); a.depth = 1000;
	if (!csHasFlag("theoDoneTalking")) talkerAdd("theo02", -20, -8, 100, 8, t2OnTalk);
}

// ------------------------------------------------------------------ CS02_Journal (Old Site: the journal on the desk, InteractTrigger "ch2_poem") + PoemPage
// Art: Gui "poempage" (tools/cs_images.d/cs_a.txt -> sub "cs/poempage"). The page's own Update timer only drives the continue button's bob.
static Coro poemEaseIn() { // PoemPage.EaseIn: from the screen center + (0, 200) to the center
	HudPage &p = hudPage; Audio::Play("event:/game/03_resort/memo_in");
	float cx = 960.f, cy = 540.f, fy = cy + 200.f;
	for (float t = 0.f; t < 1.f; t += DT) {
		float e = easeCubeOut(t); p.x = cx; p.y = fy + (cy - fy) * e; p.alpha = e; p.rot = -0.1f + (0.05f - -0.1f) * e; p.timer += DT;
		co_await waitFrame();
	}
}
static Coro poemEaseOut() { // PoemPage.EaseOut: up to the center - (0, 200), fading, tilting
	HudPage &p = hudPage; Audio::Play("event:/game/03_resort/memo_out"); p.easingOut = true;
	float fx = p.x, fy = p.y, tx = 960.f, ty = 540.f - 200.f, rf = p.rot, rt = p.rot + 0.1f;
	for (float t = 0.f; t < 1.f; t += DT * 1.5f) {
		float e = easeCubeIn(t); p.x = fx + (tx - fx) * e; p.y = fy + (ty - fy) * e; p.alpha = 1.f - e; p.rot = rf + (rt - rf) * e; p.timer += DT;
		co_await waitFrame();
	}
	hudPageRemove(); // RemoveSelf
}
Coro cs02Journal() { // CS02_Journal.Routine
	player.setState(StDummy);
	if (!csHasFlag("poem_read")) { co_await sub(csSay("ch2_journal")); co_await waitSeconds(0.1f); }
	hudPage = HudPage(); HudPage &p = hudPage; p.on = true; p.memo = false; p.paper = findSub("cs/poempage"); // PoemPage ctor (Position (0, 0), alpha 1 until EaseIn runs)
	if (p.paper >= 0) { p.w = subs[p.paper].w * 6.f; p.h = subs[p.paper].h * 6.f; }
	p.text = pageLayout(dialogClean("CH2_POEM"), (float)(int)((p.w - 120.f) / 0.7f));
	co_await sub(poemEaseIn());
	while (!csMenuIn.confirm) { hudPage.timer += DT; co_await waitFrame(); }
	Audio::Play("event:/ui/main/button_lowkey");
	co_await sub(poemEaseOut());
}
void cs02JournalEnd(bool) { csPlayerRelease(); player.setState(StNormal); csSetFlag("poem_read"); hudPageRemove(); } // CS02_Journal.OnEnd

// ------------------------------------------------------------------ DreamMirror (Celeste/DreamMirror.cs) + CS02_Mirror (Old Site: the mirror that breaks and gives the dream dash)
// Ent E_MIRROR: x/y = Position (bottom center), aux = index into `mirrors`; the InteractRoutine hitbox is cx/cy/len/pct (48x71 at (-24, -71)), counter = its stage (0 waiting, 1 touched, 2 left).
// Art: objects/mirror/frame (64x39, JustifyOrigin(0.5, 1)), glassbg / glassfg (54x29 / 54x73) via tools/cs_textures.d/cs_a.txt, Sprites.xml "glass" (idle / break / broken).
// The reflection buffer is a VirtualRenderTarget (glassbg 54x29) filled in BeforeRender (mirrorBeforeRender: glassbg, the reflection Entity = PlayerHair + PlayerSprite(Badeline), the two glassfg shine copies)
// and drawn at White * 0.7 (a plat_rt target blitted with alpha 0.7). Without a target (allocation failed) the same elements are drawn straight into a clip window, each at 0.7.
// Not modelled: P_Shatter-independent parts of the sprite OnFrameChange footstep sfx, the Audio/Rumble calls.
std::deque<MirrorData> mirrors;
MirrorData *mirrorOf(const Ent &e) { return e.aux >= 0 && e.aux < (int)mirrors.size() ? &mirrors[(size_t)e.aux] : nullptr; }
static const char *const MIRROR_ANIMS[A_COUNT] = {"idle", "lookUp", "runFast", "push", "dash", "jumpSlow", "fallSlow", "jumpFast", "fallFast", "duck", "climbUp", "wallslide", "skid", "tired", "starFly"};
static int mirRt = -2; // the 54x29 buffer: a plat_rt target is a full 320x180 view (1:1 texels), the buffer occupies its top-left 54x29 and the whole target is blitted at (Position - Origin)
void mirrorLoad(Ent &e) { // DreamMirror ctor + Added
	e.collidable = false; e.cx = -24; e.len = 48; e.cy = -71; e.pct = 71; e.counter = 0;
	mirrors.emplace_back(); MirrorData &m = mirrors.back(); e.aux = (int)mirrors.size() - 1;
	m.glass.create("glass"); m.glass.play("idle");
	m.smashed = invDreamDash;                                  // smashed = Session.Inventory.DreamDash
	if (m.smashed) { m.glass.play("broken"); m.smashEnded = true; }
	else {
		m.refl.create("badeline"); m.hasRefl = true; m.interact = true;
		m.hair.color = 0x9B3FB5FFu; m.hair.start(0.f, 0.f); // reflectionHair.Start(): the reflection Entity is still at (0, 0) and Facing is 0
	}
}
static void mirrorClear() { mirrors.clear(); }
static Coro cs02Mirror(int mi);
static void cs02MirrorEnd(bool skipped);
static int csmDir = 1; static float csmEndX = 0; static int mirrorCs = -1;                                      // the mirror Ent of the running CS02_Mirror
void mirrorUpdate(int i) { // DreamMirror.Update + InteractRoutine
	Ent &e = ents[(size_t)i]; MirrorData *m = mirrorOf(e); const Player &p = player;
	if (!m) return;
	m->glass.update();
	if (m->hasRefl) { // reflection.Update(); reflectionHair.Facing = Sign(Sprite.Scale.X); reflectionHair.AfterUpdate() (Position / Scale / animation are set in BeforeRender, after the player moved)
		m->refl.update(DT);
		m->hair.facing = m->refl.scx > 0.f ? 1 : m->refl.scx < 0.f ? -1 : 0;
		m->hair.after(m->refl, m->rx, m->ry, m->refl.scy);
	}
	if (!m->interact) return;
	float hl = e.x + e.cx, hr = hl + e.len, ht = e.y + e.cy, hb = ht + e.pct;
	bool hit = !p.dead && overlap(p.left(), p.top(), p.right(), p.bottom(), (int)hl, (int)ht, (int)hr, (int)hb);
	if (e.counter == 0) { if (hit) { e.counter = 1; e.cx -= 16; e.len += 32; /* Audio.SetMusic(null) */ } }
	else if (e.counter == 1 && !hit) { // Scene.Add(new CS02_Mirror(player, this))
		e.counter = 2; m->interact = false; mirrorCs = i; csmDir = 1; csmEndX = 0.f; // direction / playerEndX are only set when the Cutscene coroutine first runs
		csStart("CS02_Mirror", cs02Mirror(i), cs02MirrorEnd);
	}
}
// The buffer contents at screen offset (ox, oy): glassbg, the reflection Entity (Hair then Sprite), the glassfg shine; amul multiplies every element's alpha (1 inside the target, 0.7 in the fallback)
static void mirrorBufferDraw(MirrorData &m, float ox, float oy, float amul) {
	static int bg = -2, fg = -2; if (bg == -2) { bg = findSub("objects/mirror/glassbg"); fg = findSub("objects/mirror/glassfg"); }
	plat_alpha = amul; drawSub(bg, ox, oy, 0.f, 0.f); plat_alpha = 1.f;
	if (m.hasRefl) { m.hair.render(m.refl, ox, oy, m.refl.scx, amul); m.refl.render(m.rx, m.ry, -ox, -oy, 0, amul); }
	if (fg >= 0) { int gh = subs[fg].h; plat_alpha = m.shineAlpha * amul; drawSub(fg, ox, oy + m.shineOffset, 0.f, 0.f); drawSub(fg, ox, oy + m.shineOffset - (float)gh, 0.f, 0.f); plat_alpha = 1.f; }
}
void mirrorBeforeRender() { // DreamMirror.BeforeRender (a BeforeRenderHook: runs after the whole update, before the level is drawn)
	const Player &p = player; bool any = false; bool used = false;
	for (Ent &e : ents) {
		if (e.removed || e.type != E_MIRROR) continue;
		MirrorData *m = mirrorOf(e); if (!m || m->smashed) continue;
		any = true; if (p.dead) continue; // Tracker.GetEntity<Player>() == null: return
		if (m->autoRefl && m->hasRefl) { // reflection.Position = (X - player.X, player.Y - Y) + Origin; Scale.X = -Facing * |player Scale.X|, Scale.Y = player Scale.Y; Play(the player's animation)
			m->rx = (float)(e.x - p.x) + 27.f; m->ry = (float)(p.y - e.y) + 29.f;
			m->refl.scx = (float)(-p.facing) * fabsf(p.scaleX); m->refl.scy = p.scaleY;
			const char *id = p.csAnimOn ? p.csSpr.currentId.c_str() : (p.anim >= 0 && p.anim < A_COUNT ? MIRROR_ANIMS[p.anim] : "idle");
			if (id && *id && m->refl.currentId != id && m->refl.has(id)) m->refl.play(id);
		}
		if (m->updateShine) { static int fg = -2; if (fg == -2) fg = findSub("objects/mirror/glassfg"); float gh = fg >= 0 ? (float)subs[fg].h : 73.f; m->shineOffset = gh - (float)(int)fmodf(camY * 0.8f, gh); } // shineOffset = glassfg.Height - (int)(Camera.Y * 0.8 % Height)
		if (used) { m->slot = -1; continue; } // one target: a second mirror in the map would use the direct path
		if (mirRt == -2) mirRt = plat_rt_create(VIEW_W, VIEW_H);
		if (mirRt >= 0) {
			bool wasClip = clipOn; float cl = clipL, ct = clipT, cr = clipR, cb = clipB;
			plat_rt_set(mirRt); plat_rt_clear(0x00000000u);
			clipSet(0.f, 0.f, 54.f, 29.f); // the buffer is 54 x 29: anything the reflection draws outside it is cut
			mirrorBufferDraw(*m, 0.f, 0.f, 1.f);
			plat_rt_set(-1); clipOn = wasClip; clipL = cl; clipT = ct; clipR = cr; clipB = cb;
			m->slot = 0; used = true;
		} else m->slot = -1;
	}
	if (!any && mirRt >= 0) { plat_rt_free(mirRt); mirRt = -2; } // no unbroken DreamMirror left in the map: give the target back
}
void mirrorDraw(const Ent &e, float cx, float cy, bool front) { // glass (depth 9500) then the frame entity (depth 9000)
	if (front || e.removed || !e.visible) return;
	MirrorData *m = mirrorOf(e); if (!m) return;
	float wx = (float)e.x - cx, wy = (float)e.y - cy;
	if (m->smashed) m->glass.render((float)e.x, (float)e.y, cx, cy);
	else { // Draw(mirror.Target, Position - Origin, White * 0.7)
		float bx = wx - 27.f, by = wy - 29.f;
		if (m->slot >= 0 && mirRt >= 0) plat_rt_blit(mirRt, RT_BLIT_OVER, bx, by, (float)VIEW_W, (float)VIEW_H, 0.7f); // the target is transparent outside the 54x29 buffer
		else { clipSet(bx, by, bx + 54.f, by + 29.f); mirrorBufferDraw(*m, bx, by, 0.7f); clipOff(); } // no target: every element at 0.7
	}
	static int fr = -2; if (fr == -2) fr = findSub("objects/mirror/frame");
	if (fr >= 0) drawSub(fr, floorf(wx), floorf(wy), subs[fr].w * 0.5f, (float)subs[fr].h);
}

static Coro mirrorBreakRoutine(int mi, int direction) { // DreamMirror.BreakRoutine
	Ent &e = ents[(size_t)mi]; MirrorData &m = *mirrorOf(e);
	m.autoRefl = false;
	m.refl.play("runFast");
	while (fabsf(m.rx - 27.f) > 3.f) { m.rx += (float)(direction * 32) * DT; co_await waitFrame(); }
	m.refl.play("idle");
	co_await waitSeconds(0.65f);
	co_await waitSeconds(0.15f);
	m.updateShine = false;
	while (m.shineOffset != 33.f || m.shineAlpha < 1.f) { m.shineOffset = approach(m.shineOffset, 33.f, DT * 120.f); m.shineAlpha = approach(m.shineAlpha, 1.f, DT * 4.f); co_await waitFrame(); }
	m.smashed = true;
	m.glass.play("break");
	co_await waitSeconds(0.6f);
	levelShake();
	mirrorShatterFx((float)e.x, (float)e.y, m.glass);
	m.smashEnded = true;
	float bx = (float)e.x - 27.f + m.rx, by = (float)e.y - 29.f + m.ry; // badeline = new BadelineDummy(reflection.Position + Position - glass.Origin)
	bdCreate(bx, by); bdf.floatness = 0.f;
	if (Actor *b = bdActor()) { b->spr.play("idle"); b->facing = m.refl.scx < 0.f ? -1 : 1; if (b->hair) for (int k = 0; k < 4; k++) { b->hair->nx[k] = m.hair.nx[k]; b->hair->ny[k] = m.hair.ny[k]; } } // badeline.Hair.Nodes[i] = reflectionHair.Nodes[i] (copied as they are: buffer space)
	m.hasRefl = false;
	co_await waitSeconds(1.2f);
	float speed = (float)(-direction) * 32.f;
	if (Actor *b = bdActor()) { b->facing = -direction; b->spr.play("runFast"); }
	while (Actor *b = bdActor()) {
		if (!(fabsf(b->x - (float)e.x) < 60.f)) break;
		speed += DT * (float)(-direction) * 128.f; b->x += speed * DT;
		co_await waitFrame();
	}
	if (Actor *b = bdActor()) b->spr.play("jumpFast");
	while (Actor *b = bdActor()) {
		if (!(fabsf(b->x - (float)e.x) < 128.f)) break;
		speed += DT * (float)(-direction) * 128.f; b->x += speed * DT; b->y -= fabsf(speed) * DT * 0.8f;
		co_await waitFrame();
	}
	if (Actor *b = bdActor()) b->dead = true; // badeline.RemoveSelf()
	co_await waitSeconds(1.5f);
}
static Coro cs02MirrorZoomBack() { co_await waitSeconds(1.2f); co_await sub(csZoomBack(3.f)); } // ZoomBack: 1.2 s then Level.ZoomBack(3)
static Coro cs02Mirror(int mi) { // CS02_Mirror.Cutscene
	Ent &e = ents[(size_t)mi]; Player &p = player;
	csmDir = (int)sgn((float)p.x - (float)e.x);
	p.setState(StDummy);
	csmEndX = (float)(8 * csmDir);
	co_await waitSeconds(1.f);
	p.facing = -csmDir;
	co_await waitSeconds(0.4f);
	co_await sub(csPlayerRunTo((float)e.x + csmEndX));
	co_await waitSeconds(0.5f);
	co_await sub(csZoomTo((float)e.x - camX, (float)e.y - camY - 24.f, 2.f, 1.f)); // level.ZoomTo(mirror.Position - Camera.Position - (0, 24), 2, 1)
	co_await waitSeconds(0.5f);
	co_await sub(mirrorBreakRoutine(mi, csmDir));
	p.csPlay("lookUp"); // DummyAutoAnimate = false; Sprite.Play("lookUp")
	{ float tx = camX, ty = camY - 80.f; co_await sub(csCamTo(tx, ty, 1.f / 1.2f)); } // for (ease = 0; ease < 1; ease += dt * 1.2)
	csSideStart(cs02MirrorZoomBack());
	int dbIdx = -1; for (size_t b = 0; b < ents.size(); b++) if (ents[b].type == E_DREAMBLOCK && !ents[b].removed) { dbIdx = (int)b; break; } // Scene.Entities.FindFirst<DreamBlock>()
	if (dbIdx >= 0) { // yield return dreamBlock.Activate()
		dbActivateReset(); dbActEnt = dbIdx;
		co_await waitSeconds(1.f);
		{ // Shaker(on: true), Interval 0.02: shake = Calc.Random.ShakeVector() every interval; whiteFill = CubeIn(p)
			float shT = 0.f;
			for (float t = 0.f; t < 1.f; t += DT) {
				shT -= DT; if (shT <= 0.f) { shT = 0.02f; dbShakeX = (float)brTileShake(); dbShakeY = (float)brTileShake(); }
				dbWhiteFill = t * t * t; co_await waitFrame();
			}
			dbShakeX = dbShakeY = 0.f; // shaker.On = false
		}
		co_await waitSeconds(0.5f);
		dbActOn = true; dbWhiteHeight = 1.f; dbWhiteFill = 1.f; // ActivateNoRoutine(), whiteHeight = whiteFill = 1
		for (float t = 1.f; t > 0.f; t -= DT * 0.5f) { // whiteHeight = p
			dbWhiteHeight = t;
			if (sceneOnInterval(0.1f)) { const Ent &b = ents[(size_t)dbIdx]; for (int n = 0; (float)n < (float)b.w; n += 4) pEmit(PS_FG, PT_Strawberry_P_WingsBurst, (float)b.x + (float)n, (float)b.y + (float)b.h * dbWhiteHeight + 1.f); } // ParticlesFG.Emit(P_WingsBurst)
			if (sceneOnInterval(0.1f)) levelShake();
			co_await waitFrame();
		}
		for (float f = 1.f; f > 0.f; f -= DT * 3.f) { dbWhiteFill = f; co_await waitFrame(); } // whiteFill -= dt * 3
		dbWhiteFill = 0.f;
		dbActivateReset();
	}
	co_await waitSeconds(0.5f);
}
static void cs02MirrorEnd(bool skipped) { // CS02_Mirror.OnEnd
	Ent &e = ents[(size_t)mirrorCs]; MirrorData *m = mirrorOf(e); Player &p = player;
	if (m) { m->updateShine = false; m->smashed = true; m->smashEnded = true; m->hasRefl = false; m->glass.play("broken"); } // mirror.Broken(WasSkipped)
	if (skipped) { if (Actor *b = bdActor()) b->dead = true; }
	p.setState(StNormal); p.csAuto(); p.spdX = p.spdY = 0;
	p.x = (int)((float)e.x + csmEndX);
	p.facing = csmDir != 0 ? -csmDir : 1;
	csCamRelease(); csResetZoom(); // level.ResetZoom()
	invDreamDash = true; // level.Session.Inventory.DreamDash = true (the DreamBlocks' ActivateNoRoutine)
	dbActivateReset(); // a skipped cutscene leaves no flash / shake behind
	game_log("mirror: dream dash on");
}

// This module's cutscene starters, hooks and events (called once from registerGameHooks, core/hooks.cpp).
void registerCh0Ch2Hooks() {
	csAddRoomHook(cs00GrannyRoom);
	csAddStarter(startCs00Granny);
	csAddRoomHook(t1Room);
	csAddRoomHook(t2Room);
	csAddInteract("ch2_poem", [](Ent &) { csStart("CS02_Journal", cs02Journal(), cs02JournalEnd); }, false);
}
