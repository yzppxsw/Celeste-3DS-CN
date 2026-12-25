// playback.cpp - Farewell scenery around the WaveDash tutorial, ported from the decompile:
//   PlaybackBillboard (+ its FG layer)   "playbackBillboard"   Celeste/PlaybackBillboard.cs   (d.x, d.y, d.w, d.h)
//   KevinsPC                             "kevins_pc"           Celeste/KevinsPC.cs
//   WaveDashTutorialMachine (building)   "wavedashmachine"     Celeste/WaveDashTutorialMachine.cs
//   DetachStrawberryTrigger              "detachFollowersTrigger" Celeste/DetachStrawberryTrigger.cs (d.flags = Global, d.nx / d.ny = Target; the flight state lives in profile.cpp's FBerry)
// NOT ported (listed here and in ROADMAP.md):
//   * PlayerPlayback ("playbackTutorial"): the tutorial ghost needs the player_playback sprite mode, PlayerHair and the Content/Tutorials timelines (not converted); nothing is drawn.
//   * WaveDashPresentation / WaveDashPage00..06 / WaveDashPlaybackTutorial / the machine's TalkComponent and InteractRoutine are in wavedash.cpp. The building (back, front, neon, noise), the roof JumpThru, the front wall Solid, the inside
//     fade and the camera zoom (ZoomSnap(160, 90, 1 + QuadInOut(cameraEase) * 0.75)) are ported.
//   * the cafe sign SoundSource stop / start and the inside-cafe snapshot, TransitionUpdate.
#include "game_internal.h"

// ---------------------------------------------------------------- PlaybackBillboard
 // image position relative to the entity (px), tile column / row in scenery/tvSlices (8x8 cells)
std::deque<PbData> pbd;
std::deque<KpcData> kpd;
  // wavedash.cpp
static int wdmSignKey(const Ent &e) { return e.entIdx * 8 + 6; } // Audio::EntSource slot of the machine's signSfx
std::deque<WdmData> wdmd;
int wdmWallSurface(int l, int r, int yb) { // WaveDashTutorialMachine.Awake: frontWall.SurfaceSoundIndex = 42 (SurfaceIndex.MoonCafe); the strip [l, r) x [yb, yb + 1) is the Player's feet probe
	for (const WdmData &w : wdmd) if (w.wall >= 0 && w.wall < (int)ents.size()) { const Ent &s = ents[(size_t)w.wall]; if (l < s.r() && r > s.l() && yb >= s.t() && yb < s.b()) return 42; }
	return -1;
}
void playbackClear() { if (!wdmd.empty()) Audio::CafeSnapshotEnd(); pbd.clear(); kpd.clear(); wdmd.clear(); } // Dispose: ReleaseSnapshot

void pbLoad(Ent &e) { e.collidable = false; e.aux = (int)pbd.size(); pbd.push_back(PbData()); } // Collider = Hitbox(w, h); decoration only (collidable false: nothing collides with it in the port)
void kpcLoad(Ent &e) { e.w = e.h = 0; e.collidable = false; e.aux = (int)kpd.size(); kpd.push_back(KpcData()); }
void wdmLoad(Ent &e) { e.w = e.h = 0; e.collidable = false; e.aux = (int)wdmd.size(); wdmd.push_back(WdmData()); }

static bool pbCell(int bx, int by) { // !Empty(): Scene.CollideCheck<PlaybackBillboard>(Rectangle(X + x * 8, Y + y * 8, 8, 8))
	for (const Ent &o : ents) {
		if (o.type != E_PBBILLBOARD || o.removed) continue;
		if (overlap(bx, by, bx + 8, by + 8, o.d.x, o.d.y, o.d.x + o.d.w, o.d.y + o.d.h)) return true;
	}
	return false;
}
static void pbAutoTile(const Ent &e, PbData &pd, int x, int y) { // PlaybackBillboard.AutoTile
	auto occupied = [&](int dx, int dy) { return pbCell(e.d.x + dx * 8, e.d.y + dy * 8); };
	if (occupied(x, y)) return; // Empty(x, y) is false
	bool flag = occupied(x - 1, y), flag2 = occupied(x + 1, y), flag3 = occupied(x, y - 1), flag4 = occupied(x, y + 1);
	bool flag5 = occupied(x - 1, y - 1), flag6 = occupied(x + 1, y - 1), flag7 = occupied(x - 1, y + 1), flag8 = occupied(x + 1, y + 1);
	int ti = -1, tj = -1;
	if (!flag2 && !flag4 && flag8) { ti = 0; tj = 0; }
	else if (!flag && !flag4 && flag7) { ti = 2; tj = 0; }
	else if (!flag3 && !flag2 && flag6) { ti = 0; tj = 2; }
	else if (!flag3 && !flag && flag5) { ti = 2; tj = 2; }
	else if (flag2 && flag4) { ti = 3; tj = 0; }
	else if (flag && flag4) { ti = 4; tj = 0; }
	else if (flag2 && flag3) { ti = 3; tj = 2; }
	else if (flag && flag3) { ti = 4; tj = 2; }
	else if (flag4) { ti = 1; tj = 0; }
	else if (flag2) { ti = 0; tj = 1; }
	else if (flag) { ti = 2; tj = 1; }
	else if (flag3) { ti = 1; tj = 2; }
	if (ti >= 0) pd.tiles.push_back({x * 8, y * 8, ti, tj});
}
void playbackRoomLoaded() { // Awake: the frame tiles around every billboard
	for (size_t k = 0; k < ents.size(); k++) {
		const Ent &e = ents[k]; if (e.type != E_PBBILLBOARD || e.removed) continue;
		PbData &pd = pbd[(size_t)e.aux]; pd.tiles.clear();
		int num = e.d.w / 8, num2 = e.d.h / 8;
		for (int kk = -1; kk <= num; kk++) { pbAutoTile(e, pd, kk, -1); pbAutoTile(e, pd, kk, num2); }
		for (int l = 0; l < num2; l++) { pbAutoTile(e, pd, -1, l); pbAutoTile(e, pd, num, l); }
	}
	// WaveDashTutorialMachine.Added / Awake: the roof JumpThru and the front wall Solid
	size_t n = ents.size();
	for (size_t k = 0; k < n; k++) {
		if (ents[k].type != E_WAVEDASHMACHINE || ents[k].removed) continue;
		int ex = ents[k].d.x, ey = ents[k].d.y, ri = ents[k].roomIdx, ei = ents[k].entIdx;
		Ent jt{}; jt.d.type = E_JUMPTHRU; jt.type = E_JUMPTHRU; jt.d.x = jt.x = ex - 41; jt.d.y = jt.y = ey - 59; jt.w = jt.d.w = 88; jt.h = jt.d.h = 5;
		jt.d.nx = jt.x; jt.d.ny = jt.y; jt.d.flags = 0; jt.collidable = true; jt.roomIdx = ri; jt.entIdx = ei + 60000;
		loadNewEntity(jt); ents.push_back(jt);
		Ent s{}; s.type = E_DECALSOLID; s.d.type = E_DECALSOLID; s.x = ex - 41; s.y = ey - 59; s.w = 88; s.h = 38; s.d.x = s.x; s.d.y = s.y; s.d.w = s.w; s.d.h = s.h; s.d.nx = s.d.ny = s.d.flags = 0;
		s.collidable = true; s.roomIdx = ri; s.entIdx = ei + 61000;
		wdmd[(size_t)ents[k].aux].wall = (int)ents.size(); ents.push_back(s);
		{ SoundSource &ss = Audio::EntSource(wdmSignKey(ents[k]), (float)ex, (float)ey); ss.posX = 8.f; ss.posY = -16.f; ss.Play("event:/new_content/env/local/cafe_sign"); } // Awake: signSfx = new SoundSource((8, -16), cafe_sign)
	}
	for (size_t k = 0; k < n; k++) // KevinsPC: Add(sfx = new SoundSource("event:/new_content/env/local/kevinpc")) at (0, -16)
		if (ents[k].type == E_KEVINSPC && !ents[k].removed) Audio::RoomSourceAdd("event:/new_content/env/local/kevinpc", (float)ents[k].d.x, (float)ents[k].d.y - 16.f);
}

void pbUpdate(int i) { if (sceneOnInterval(0.1f)) pbd[(size_t)ents[(size_t)i].aux].seed++; }
void kpcUpdate(int i) { kpd[(size_t)ents[(size_t)i].aux].timer += DT; }

void wdmUpdate(int i) {
	const Ent &e = ents[(size_t)i]; WdmData &w = wdmd[(size_t)e.aux]; const Player &p = player;
	float X = (float)e.d.x, Y = (float)e.d.y;
	if (!p.dead && !wdInCutscene()) { // WaveDashTutorialMachine.Update: the inside test and the zoom only run while the interaction is not
		if (w.wall >= 0) ents[(size_t)w.wall].collidable = true;
		bool wallHit = overlap(p.left(), p.top(), p.right(), p.bottom(), e.d.x - 41, e.d.y - 59, e.d.x - 41 + 88, e.d.y - 59 + 38);
		bool flag = ((float)p.x > X - 37.f && (float)p.x < X + 46.f && (float)p.y > Y - 58.f) || wallHit;
		if (flag != w.inside) { // playerInside changed: the sign stops and the cafe snapshot starts, or the reverse
			w.inside = flag; SoundSource &ss = Audio::EntSource(wdmSignKey(e), X, Y);
			if (w.inside) { ss.Stop(); Audio::CafeSnapshotBegin(); } else { ss.Play("event:/new_content/env/local/cafe_sign"); Audio::CafeSnapshotEnd(); }
		}
		csZoomSnap(160.f, 90.f, 1.f + easeQuadInOut(w.cameraEase) * 0.75f); // SceneAs<Level>().ZoomSnap(new Vector2(160f, 90f), ...)
	}
	if (w.inside && !wdInCutscene() && talkUpdate(ents[(size_t)i], X, Y, -12, -8, 24, 8, false, 0.f, -50.f)) wdStart(i); // TalkComponent(Rectangle(-12, -8, 24, 8), (0, -50), OnInteract), Enabled = playerInside
	if (w.wall >= 0) ents[(size_t)w.wall].collidable = !w.inside; // frontWall.Collidable = !playerInside
	w.insideEase = approach(w.insideEase, w.inside ? 1.f : 0.f, DT * 4.f);
	w.cameraEase = approach(w.cameraEase, w.inside ? 1.f : 0.f, DT * 2.f);
	w.noiseT += DT; w.neonT += DT;
	if (sceneOnInterval(0.05f)) { unsigned r = prNext() & 3u; w.noiseSx = (r & 1u) ? -1.f : 1.f; w.noiseSy = (r & 2u) ? -1.f : 1.f; } // Calc.Random.Choose of the four flips
}

// ---------------------------------------------------------------- drawing
static void pbDrawPiece(int s, float sx, float sy, float dx, float dy, float w, float h, float cx, float cy) { // texels (sx, sy, w, h) of sub s at world (dx, dy)
	clipSet(dx - cx, dy - cy, dx - cx + w, dy - cy + h);
	drawSub(s, dx - cx - sx, dy - cy - sy, 0.f, 0.f);
	clipOff();
}
static uint32_t pbRand(uint32_t &seed) { seed ^= seed << 13; seed ^= seed >> 17; return seed; } // PseudoRand (sic: no third shift)
static float pbRange(uint32_t &seed, float mn, float mx) { return mn + (float)(pbRand(seed) % 1000u) / 1000.f * (mx - mn); }
static void pbDrawNoise(int bx, int by, int bw, int bh, uint32_t seed, float alpha, float cx, float cy) { // PlaybackBillboard.DrawNoise (texture util/noise, 128x128)
	int s = findSub("util/noise"); if (s < 0) return;
	float ox = pbRange(seed, 0.f, 64.f), oy = pbRange(seed, 0.f, 64.f);
	plat_alpha = alpha;
	for (float num = 0.f; num < (float)bw; num += 64.f) {
		float num2 = fminf((float)bw - num, 64.f);
		for (float num3 = 0.f; num3 < (float)bh; num3 += 64.f) {
			float num4 = fminf((float)bh - num3, 64.f);
			pbDrawPiece(s, (float)(int)ox, (float)(int)oy, (float)bx + num, (float)by + num3, num2, num4, cx, cy);
		}
	}
	plat_alpha = 1.f;
}
void pbDraw(const Ent &e, float cx, float cy, bool front) { // Depth 9010 (BG) + FG at 9005: both behind the player
	if (front || e.removed) return;
	if (e.d.x + e.d.w + 8 < cx || e.d.x - 8 > cx + 320.f || e.d.y + e.d.h + 8 < cy || e.d.y - 8 > cy + 180.f) return;
	bloomAddRect((float)e.d.x, (float)e.d.y, (float)e.d.w, (float)e.d.h, 0.4f); // CustomBloom(RenderBloom): Draw.Rect(Collider, White * 0.4)
	const PbData &pd = pbd[(size_t)e.aux];
	int tv = findSub("scenery/tvSlices");
	if (tv >= 0) for (const PbTile &t : pd.tiles) pbDrawPiece(tv, (float)(t.ti * 8), (float)(t.tj * 8), (float)(e.d.x + t.x), (float)(e.d.y + t.y), 8.f, 8.f, cx, cy); // Image(tile) at (x, y) * 8
	rect((float)e.d.x - cx, (float)e.d.y - cy, (float)e.d.w, (float)e.d.h, 0x1D1838FFu); // BackgroundColor = Lerp(DarkSlateBlue, Black, 0.6)
	pbDrawNoise(e.d.x, e.d.y, e.d.w, e.d.h, pd.seed, 0.1f, cx, cy);
	// FG: noise again, then the teal scanlines
	pbDrawNoise(e.d.x, e.d.y, e.d.w, e.d.h, pd.seed, 0.1f, cx, cy);
	for (int i = e.d.y; (float)i < (float)(e.d.y + e.d.h); i += 2) {
		float num = 0.05f + (1.f + sinf((float)i / 16.f + sceneTime * 2.f)) / 2.f * 0.2f;
		rect((float)e.d.x - cx, (float)i - cy, (float)e.d.w, 1.f, 0x00808000u | (uint32_t)(num * 255.f)); // Color.Teal * num
	}
}
void kpcDraw(const Ent &e, float cx, float cy, bool front) { // Depth 8999
	if (front || e.removed) return;
	const KpcData &k = kpd[(size_t)e.aux];
	int pc = findSub("objects/kevinspc/pc"), sp = findSub("objects/kevinspc/spectogram");
	if (pc >= 0) drawSub(pc, (float)e.d.x - cx, (float)e.d.y - cy, 48.f, 64.f); // JustifyOrigin(0.5, 1)
	if (sp >= 0) {
		float num = 112.f - 32.f; int x = (int)fmodf(k.timer * (num / 22.f), num);
		float dx = (float)e.d.x - 16.f, dy = (float)e.d.y - 39.f;
		pbDrawPiece(sp, (float)x, 0.f, dx, dy, 32.f, 18.f, cx, cy);
		rect(dx - cx, dy - cy, 32.f, 18.f, 0x00000040u); // Color.Black * 0.25
	}
}
void wdmDraw(const Ent &e, float cx, float cy, bool front) {
	if (e.removed) return;
	const WdmData &w = wdmd[(size_t)e.aux];
	float px = (float)e.d.x - cx, py = (float)e.d.y - cy;
	if (!front) { // Depth 1000: back, noise, front left
		int b = findSub("objects/wavedashtutorial/building_back"), l = findSub("objects/wavedashtutorial/building_front_left");
		if (b >= 0) drawSub(b, px, py, 60.f, 79.f);
		char nm[64]; snprintf(nm, sizeof nm, "objects/wavedashtutorial/noise%02d", (int)(w.noiseT / 0.05f) % 3);
		int ns = findSub(nm);
		if (ns >= 0) { plat_alpha = 0.5f; drawSub(ns, px, py - 30.f, 16.f, 9.f, w.noiseSx, w.noiseSy); plat_alpha = 1.f; }
		if (l >= 0 && w.insideEase < 1.f) { plat_alpha = 1.f - w.insideEase; drawSub(l, px, py, 60.f, 79.f); plat_alpha = 1.f; }
	} else { // frontEntity (Depth -10500): front right + neon
		int r = findSub("objects/wavedashtutorial/building_front_right");
		char nm[64]; snprintf(nm, sizeof nm, "objects/wavedashtutorial/neon_%02d", (int)(w.neonT / 0.07f) % 15);
		int nn = findSub(nm);
		if (w.insideEase < 1.f) {
			plat_alpha = 1.f - w.insideEase;
			if (r >= 0) drawSub(r, px, py, 60.f, 79.f);
			if (nn >= 0) drawSub(nn, px, py, 60.f, 79.f);
			plat_alpha = 1.f;
		}
	}
}

// ---------------------------------------------------------------- DetachStrawberryTrigger
void detachUpdate(int i) { // OnEnter: every Strawberry follower flies to Target (DetatchFollower)
	Ent &e = ents[(size_t)i]; const Player &p = player;
	bool inside = !p.dead && overlap(p.left(), p.top(), p.right(), p.bottom(), e.x, e.y, e.x + e.w, e.y + e.h);
	if (inside && !e.flag) {
		for (int n = (int)berries.size() - 1; n >= 0; n--) {
			FBerry &b = berries[(size_t)n];
			if (b.kind != 0 || !b.following || b.collected) continue;
			float dx = b.x - (float)e.d.nx, dy = b.y - (float)e.d.ny;
			b.following = false; b.noReturn = true; b.detaching = true; b.dtT = 0.f; b.dtDur = sqrtf(dx * dx + dy * dy) / 200.f; if (b.dtDur < 0.001f) b.dtDur = 0.001f;
			b.dtFx = b.x; b.dtFy = b.y; b.dtTx = (float)e.d.nx; b.dtTy = (float)e.d.ny;
			Audio::Play("event:/new_content/game/10_farewell/strawberry_gold_detach", b.x, b.y);
		}
	}
	e.flag = inside;
}
