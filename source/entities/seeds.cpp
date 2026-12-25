// seeds.cpp - StrawberrySeed.cs + the seed part of Strawberry.cs + CSGEN_StrawberrySeeds.cs (ported from the decompile).
//
// A strawberry placement with nodes (converter: every node as an int16 pair in d.tiles) is a "seeded" berry: unless the session flag collected_seeds_of_<ID> is set, the berry stays hidden
// (WaitingOnSeeds) and one seed per node is spawned. Touching a seed makes it a follower of the player's Leader (an FBerry entry with kind 1 in `berries`, FollowDelay 0.2), so it shares the
// follower order / PastPoints of the carried berries. A seed is lost again (ReturnRoutine: poof, 0.05 s, burst, hidden for 0.3 + index * 0.1 s, reappear at its start with a shake) when the player
// stands on the ground for 0.15 s (after the 0.25 s grace) or moves upwards while "losing". When every seed of the berry has a leader, CSGEN_StrawberrySeeds runs: the level freezes, the seeds spin
// around the berry (4 s, camera moves to the berry), combine into it (0.6 s), the berry appears (CollectedSeeds sets the flag) and the camera returns.
// Not ported: Displacement bursts, the 
// skipping the cutscene from the pause menu, Calc.Random usage of the particle bursts (own particle stream).
#include "game_internal.h"

std::deque<Seed> seedsV;
std::vector<SeedGroup> seedGroups;
Coro seedCs; static bool seedCsRunning = false; static float seedDim = 0.f;
static EventInstance *seedSnap = nullptr; static bool seedBusPaused = false; // CSGEN_StrawberrySeeds: snapshot:/music_mains_mute and the paused gameplay buses
static const char *SEED_BUSES[4] = {"bus:/gameplay_sfx/ambience", "bus:/gameplay_sfx/char", "bus:/gameplay_sfx/game/general/yes_pause", "bus:/gameplay_sfx/game/chapters"};
static void seedEndSfx() { // EndSfx (Removed / SceneEnd)
	if (seedBusPaused) { for (const char *b : SEED_BUSES) Audio::BusPaused(b, 0); seedBusPaused = false; }
	if (seedSnap) { Audio::EndSnapshot(seedSnap); seedSnap = nullptr; }
}

void seedsClear() {
	seedEndSfx(); seedsV.clear(); seedGroups.clear(); seedCs = Coro(); seedCsRunning = false; seedDim = 0.f;
	for (size_t i = 0; i < berries.size(); i++) if (berries[i].kind == 1) { berries.erase(berries.begin() + (long)i); i--; }
}
static Ent *seedBerryEnt(const SeedGroup &g) { for (Ent &e : ents) if (e.roomIdx == g.room && e.entIdx == g.entIdx && (e.type == E_BERRY || e.type == E_GOLDBERRY)) return &e; return nullptr; }

void seedsLoad(Ent &e) { // Strawberry.Added: seeds are added to the scene unless the flag is set, the berry hides
	if (getenv("SEEDDBG") && (e.type == E_BERRY || e.type == E_GOLDBERRY)) fprintf(stderr, "seedsLoad berry room %d ent %d tiles %d removed %d\n", e.roomIdx, e.entIdx, (int)e.d.tiles.size(), (int)e.removed);
	if ((e.type != E_BERRY && e.type != E_GOLDBERRY) || e.removed || e.d.tiles.size() < 2) return;
	uint32_t id = (uint32_t)(e.roomIdx << 16 | e.entIdx);
	std::string flag = "collected_seeds_of_" + map.rooms[(size_t)e.roomIdx].name + ":" + std::to_string(e.d.id);
	if (sessFlags.count(flag)) return;
	SeedGroup g; g.room = e.roomIdx; g.entIdx = e.entIdx; g.id = id; g.flag = flag; g.bx = (float)e.x; g.by = (float)e.y;
	size_t n = e.d.tiles.size() / 2;
	bool cside = (mapIndex >= 15 && mapIndex <= 21) || mapIndex == 25, ghost = checkStrawberry(id);
	for (size_t k = 0; k < n; k++) {
		seedsV.emplace_back(); Seed &s = seedsV.back(); s.room = e.roomIdx; s.entIdx = e.entIdx; s.idx = (int)k; s.total = (int)n;
		s.sx = s.x = (float)(int16_t)e.d.tiles[k * 2]; s.sy = s.y = (float)(int16_t)e.d.tiles[k * 2 + 1]; s.ghost = ghost; s.cside = cside;
		s.sine = prFloat() * 2.f; // SineWave.Randomize
		s.attached = solidAny((int)s.x - 6, (int)s.y - 6, (int)s.x + 6, (int)s.y + 6); // StaticMover.OnAttach: Collider 24 x 24
		g.seeds.push_back((int)seedsV.size() - 1);
	}
	seedGroups.push_back(g);
	e.visible = false; e.collidable = false; // Visible = Collidable = false; WaitingOnSeeds
}
void seedsAttachSolids() { // StaticMover.SolidChecker = s.CollideCheck(this) (12 x 12 hitbox); the tiles Awake first, so a seed touching them stays put
	for (Seed &s : seedsV) {
		if (s.room != curRoom || s.following) continue;
		int si = solidFirst((int)s.x - 6, (int)s.y - 6, (int)s.x + 6, (int)s.y + 6);
		s.attachSolid = si >= 0 ? si : -1;
	}
}
void seedsSolidMoved(int si, int dx, int dy) {
	for (Seed &s : seedsV) if (s.attachSolid == si && s.room == curRoom) { s.x += (float)dx; s.y += (float)dy; s.sx += (float)dx; s.sy += (float)dy; }
}
bool seedWaiting(const Ent &e) { for (const SeedGroup &g : seedGroups) if (g.room == e.roomIdx && g.entIdx == e.entIdx) return true; return false; }

void seedOnLose(int i) { // OnLoseLeader: ReturnRoutine (unless finished)
	if (i < 0 || i >= (int)seedsV.size()) return;
	Seed &s = seedsV[(size_t)i];
	if (s.finished) return;
	s.following = false; s.losing = false;
	Audio::Play("event:/game/general/seed_poof", s.x, s.y);
	s.col = false; s.scale = 2.f; s.ret = 1; s.retT = 0.05f;
}
static int seedFollowerIdx(int i) { for (size_t k = 0; k < berries.size(); k++) if (berries[k].kind == 1 && berries[k].seedIdx == i) return (int)k; return -1; }
static void seedsBurst(const Seed &s) { for (int k = 0; k < 6; k++) { float a = prFloat() * 6.2831855f; pEmitDir(PS_FG, PT_StrawberrySeed_P_Burst, s.x + cosf(a) * 4.f, s.y + sinf(a) * 4.f, a); } }

static Coro seedCsRoutine(int gi) {
	SeedGroup &g = seedGroups[(size_t)gi];
	float camStartX, camStartY; cameraTargetAt(player.x, player.y, &camStartX, &camStartY); // entity.CameraTarget
	Audio::Play("event:/game/general/seed_complete_main", g.bx, g.by);
	seedSnap = Audio::CreateSnapshot("snapshot:/music_mains_mute");
	for (int si : g.seeds) { seedsV[(size_t)si].finished = true; seedsV[(size_t)si].wigCounter = 1.f; } // OnAllCollected: LoseFollower (finished: no return), Wiggler.Start
	for (size_t k = 0; k < berries.size(); k++) if (berries[k].kind == 1) { berries.erase(berries.begin() + (long)k); k--; }
	co_await waitSeconds(0.35f);
	levelFrozen = true; seedDim = 0.5f;
	for (const char *b : SEED_BUSES) Audio::BusPaused(b, 1); seedBusPaused = true;
	co_await waitSeconds(0.1f);
	float ang = 6.2831855f / (float)g.seeds.size(), a0 = (float)M_PI / 2.f, ax = 0.f, ay = 0.f;
	for (int si : g.seeds) { ax += seedsV[(size_t)si].x; ay += seedsV[(size_t)si].y; }
	ax /= (float)g.seeds.size(); ay /= (float)g.seeds.size();
	std::vector<float> startX, startY, offs;
	for (int si : g.seeds) { Seed &s = seedsV[(size_t)si]; startX.push_back(s.x); startY.push_back(s.y); offs.push_back(a0); a0 -= ang; s.spr.play("noFlash"); } // StartSpinAnimation(averagePos, strawberry.Position, angleOffset, 4)
	const Room &rm = map.rooms[(size_t)curRoom];
	float tcx = fminf(fmaxf(g.bx - 160.f, (float)rm.left()), (float)(rm.right() - 320)), tcy = fminf(fmaxf(g.by - 90.f, (float)rm.top()), (float)(rm.bottom() - 180)); // CameraTo target (Clamp to Level.Bounds)
	float c0x = camX, c0y = camY; csCamFree = true;
	for (float t = 0.f; t < 4.f; t += DT) {
		float tc = fminf(t / 3.5f, 1.f), ec = easeCubeInOut(tc); camX = c0x + (tcx - c0x) * ec; camY = c0y + (tcy - c0y) * ec; // camera: 3.5 s CubeInOut
		float lerpA = easeCubeIn(fminf(t / 2.f, 1.f)), q = easeCubeInOut(t / 4.f);
		for (size_t k = 0; k < g.seeds.size(); k++) {
			Seed &s = seedsV[g.seeds[k]];
			float angle = (float)M_PI / 2.f + offs[k] - (0.f + (32.201324f - 0.f) * q);
			float px = ax + (g.bx - ax) * lerpA + cosf(angle) * 25.f, py = ay + (g.by - ay) * lerpA + sinf(angle) * 25.f;
			s.x = startX[k] + (px - startX[k]) * lerpA; s.y = startY[k] + (py - startY[k]) * lerpA;
		}
		co_await waitFrame();
	}
	camX = tcx; camY = tcy;
	Audio::Play("event:/game/general/seed_complete_berry", g.bx, g.by);
	std::vector<float> sa;
	for (size_t k = 0; k < g.seeds.size(); k++) { Seed &s = seedsV[g.seeds[k]]; sa.push_back(atan2f(s.y - g.by, s.x - g.bx)); } // StartCombineAnimation(centerPos, 0.6)
	for (float t = 0.f; t < 0.6f; t += DT) {
		float pct = t / 0.6f, e = easeBigBackIn(pct), cube = easeCubeIn(pct);
		for (size_t k = 0; k < g.seeds.size(); k++) {
			Seed &s = seedsV[g.seeds[k]]; float angle = sa[k] + (sa[k] - 6.2831855f - sa[k]) * cube, len = 25.f + (0.f - 25.f) * e;
			s.x = g.bx + cosf(angle) * len; s.y = g.by + sinf(angle) * len;
		}
		co_await waitFrame();
	}
	for (int si : g.seeds) { Seed &s = seedsV[(size_t)si]; s.vis = false; seedsBurst(s); }
	if (Ent *b = seedBerryEnt(g)) { b->visible = true; b->collidable = false; } // CollectedSeeds (berries are never collidable for solids; the player collider checks seedWaiting)
	sessFlags.insert(g.flag);
	g.seeds.clear(); seedGroups[(size_t)gi].csStarted = true;
	co_await waitSeconds(0.5f);
	float dist = sqrtf((camStartX - camX) * (camStartX - camX) + (camStartY - camY) * (camStartY - camY)), dur = dist / 180.f, fx = camX, fy = camY;
	for (float t = 0.f; t < dur; t += DT) { float e = easeCubeInOut(t / dur); camX = fx + (camStartX - fx) * e; camY = fy + (camStartY - fy) * e; co_await waitFrame(); }
	camX = camStartX; camY = camStartY;
	if (dist > 80.f) co_await waitSeconds(0.25f);
	csCamFree = false; levelFrozen = false; seedDim = 0.f; // EndCutscene / OnEnd
	seedEndSfx(); // the cutscene entity is removed
	seedCsRunning = false;
}
static void seedCsTick() { if (seedCsRunning) seedCs.update(); }

static void seedGain(size_t i) { // StrawberrySeed.OnPlayer -> Leader.GainFollower
	Seed &s = seedsV[i];
	if (getenv("SEEDDBG")) fprintf(stderr, "seed %d touched f%d\n", (int)i, frameCounter);
	Audio::Play("event:/game/general/seed_touch", s.x, s.y, "count", (float)s.idx);
	FBerry b = {}; b.room = -1; b.idx = -1000 - (int)i; b.x = b.sx = s.x; b.y = b.sy = s.y; b.delay = 0.2f; b.following = true; b.kind = 1; b.seedIdx = (int)i;
	berries.push_back(b);
	s.following = true; s.col = false; s.canLose = 0.25f; s.loseTimer = 0.15f; s.wigCounter = 1.f; s.wigSine = 0.f; // OnGainLeader: wiggler.Start, canLoseTimer, loseTimer
}
static void seedsSpriteTick();
static void keysRespawn() { // a held key follows the new Leader after a death / reload: new Key(player, id) at Position + (-12 * facing, -8)
	for (size_t q = 0; q < berries.size(); q++) if (berries[q].kind == 2 && berries[q].seedIdx >= (int)heldKeys.size()) { berries.erase(berries.begin() + (long)q); q--; }
	if (player.dead) return;
	for (size_t k = 0; k < heldKeys.size(); k++) {
		if (heldKeys[k].used || heldKeys[k].turning) continue;
		bool has = false; for (const FBerry &f : berries) if (f.kind == 2 && f.seedIdx == (int)k) has = true;
		if (has) continue;
		FBerry f = {}; f.room = -1; f.idx = -2000 - (int)k - 1; f.x = f.sx = (float)player.x - 12.f * (float)player.facing; f.y = f.sy = (float)player.y - 8.f; f.delay = 0.5f; f.following = true; f.kind = 2; f.seedIdx = (int)k;
		berries.push_back(f);
	}
}
void seedsUpdate() {
	const Player &p = player;
	keysRespawn();
	seedsSpriteTick();
	for (size_t gi = 0; gi < seedGroups.size(); gi++) {
		SeedGroup &g = seedGroups[gi];
		if (g.room != curRoom || g.csStarted || g.seeds.empty()) continue;
		bool all = true; for (int si : g.seeds) if (!seedsV[(size_t)si].following) all = false;
		if (all && !seedCsRunning && !p.dead) { if (getenv("SEEDDBG")) fprintf(stderr, "seed cutscene start f%d\n", frameCounter); seedCsRunning = true; seedCs.start(seedCsRoutine((int)gi)); break; } // OnPlayer: new CSGEN_StrawberrySeeds
	}
	if (seedCsRunning) { seedCsTick(); return; }
	if (getenv("SEEDTEST") && frameCounter == 10) for (size_t i = 0; i < seedsV.size(); i++) if (seedsV[i].room == curRoom && seedFollowerIdx((int)i) < 0) seedGain(i); // host test: collect every seed
	for (size_t i = 0; i < seedsV.size(); i++) {
		Seed &s = seedsV[i];
		if (s.room != curRoom || s.finished) continue;
		s.sine += DT; // SineWave(0.5): Value = sin(pi * t), ValueOverTwo = sin(pi * t / 2)
		if (s.shake > 0.f) { s.shake -= DT; if (s.shake <= 0.f) s.shakeX = s.shakeY = 0.f; else if (sceneOnInterval(0.04f)) { s.shakeX = (float)(rand() % 3 - 1); s.shakeY = (float)(rand() % 3 - 1); } }
		if (s.ret == 1) { // ReturnRoutine: Scale 2, 0.05 s, burst, Visible = false, 0.3 + index * 0.1 s
			s.retT -= DT;
			if (s.retT <= 0.f) { seedsBurst(s); s.vis = false; s.ret = 2; s.retT = 0.3f + (float)s.idx * 0.1f; }
			continue;
		}
		if (s.ret == 2) {
			s.retT -= DT;
			if (s.retT <= 0.f) { Audio::Play("event:/game/general/seed_reappear", s.sx, s.sy, "count", (float)s.idx); s.x = s.sx; s.y = s.sy; s.shake = 0.4f; s.scale = 1.f; s.vis = true; s.col = true; s.ret = 0; }
			continue;
		}
		int fi = seedFollowerIdx((int)i);
		if (fi >= 0) { s.x = berries[(size_t)fi].x; s.y = berries[(size_t)fi].y; s.following = true; }
		else if (s.col && !p.dead) { // PlayerCollider(OnPlayer): Hitbox 12 x 12 (24 x 24 attached to a Solid)
			float hw = s.attached ? 12.f : 6.f;
			if (overlap(p.left(), p.top(), p.right(), p.bottom(), (int)floorf(s.x - hw), (int)floorf(s.y - hw), (int)floorf(s.x + hw), (int)floorf(s.y + hw))) {
				seedGain(i);
			}
		}
		if (!s.following) continue;
		if (s.canLose > 0.f) s.canLose -= DT;
		else if (p.onGround) s.losing = true; // LoseShards
		if (s.losing) {
			if (s.loseTimer <= 0.f || p.spdY < 0.f) { int k = seedFollowerIdx((int)i); if (k >= 0) berries.erase(berries.begin() + k); seedOnLose((int)i); s.losing = false; }
			else if (p.onGround) s.loseTimer -= DT;
			else { s.loseTimer = 0.15f; s.losing = false; }
		}
	}
}

static void keysRender(float cx, float cy);
void seedsRender(float cx, float cy) {
	keysRender(cx, cy);
	if (seedDim > 0.f) rect(-10, -10, VIEW_W + 20, VIEW_H + 20, 0x00000000u | (uint32_t)(seedDim * 255.f)); // FormationBackdrop (Black * 0.5)
	for (Seed &s : seedsV) {
		if (s.room != curRoom || !s.vis) continue;
		if (!s.sprInit) {
			s.sprInit = true; s.spr.create(s.ghost ? "ghostberrySeed" : s.cside ? "goldberrySeed" : "strawberrySeed"); s.spr.play("idle");
			float num2 = 0.25f + (1.f - (float)s.idx / ((float)s.total + 1.f)) * 0.75f; // PlayOffset("idle", num2)
			if (s.spr.cur && !s.spr.cur->frames.empty()) { s.spr.frame = (int)(num2 * (float)s.spr.cur->frames.size()); if (s.spr.frame >= (int)s.spr.cur->frames.size()) s.spr.frame = 0; s.spr.shown = s.spr.cur->frames[(size_t)s.spr.frame]; }
		}
		if (!s.spr.data) continue;
		float val = (float)M_PI * s.sine; s.spr.px = sinf(val) * 2.f + s.shakeX; s.spr.py = sinf(val * 0.5f) * 1.f + s.shakeY;
		float sc = s.ret == 1 ? 2.f : 1.f + 0.2f * (cosf(s.wigSine) * s.wigCounter);
		s.spr.scx = s.spr.scy = s.ret ? s.scale : sc;
		{ float t = fminf(s.pulseT / 0.5f, 1.f); // VertexLight(White, 1, 16, 24) with the pulse tween; BloomPoint(1, 12) at Position
		  lightingAdd(s.x, s.y, 0xFFFFFFFFu, s.lightA, (float)(int)(22.f + (16.f - 22.f) * t), (float)(int)(36.f + (24.f - 36.f) * t)); bloomAdd(s.x, s.y, 1.f, 12.f); }
		s.spr.render(s.x, s.y, cx, cy, 0, s.ghost ? 0.8f : 1.f);
	}
}
// advance the seed sprites once per game frame (Sprite.Update); frozen frames only advance during the cutscene (Tags.FrozenUpdate)
static void seedsSpriteTick() {
	for (Seed &s : seedsV) {
		if (s.room != curRoom) continue;
		if (s.wigCounter > 0.f) { s.wigSine += (float)M_PI * 2.f * 4.f * DT; s.wigCounter -= DT / 0.5f; if (s.wigCounter < 0.f) s.wigCounter = 0.f; } // Wiggler (0.5 s, 4 Hz)
		if (!s.sprInit || !s.spr.data) continue;
		int before = s.spr.frame; s.spr.update(); // the 20-frame idle loop: frame 19 triggers the pulse
		s.pulseT += DT; if (s.finished) s.lightA = approach(s.lightA, 0.f, DT * 4.f); // Update (finished): light.Alpha -> 0
		if (s.spr.frame == 19 && before != 19 && s.vis && s.spr.currentId == "idle") { Audio::Play("event:/game/general/seed_pulse", s.x, s.y, "count", (float)s.idx); s.pulseT = 0.f; } // + lightTween.Start()
	}
}

// Level.Frozen: only the cutscene (and the FrozenUpdate seeds / berry) run
void seedsFrozenUpdate() { seedsSpriteTick(); seedCsTick(); }

// ---- Key (Depth -1000000 while held): sprite "key" (idle frame = the port's keySpriteUpdate counter) at the follower position (or the UseRoutine curve), wiggler scale 1 + v * 0.35, Rotation during
// the insert, "enter" animation after frame 4 of the use. Hidden once the lock routine is over. Not ported: ParticleEmitter shimmer, the Turning flag on room transitions.
std::map<int, std::pair<uint32_t, Sprite>> keySprs;
static void keysRender(float cx, float cy) {
	for (size_t k = 0; k < heldKeys.size(); k++) {
		HeldKey &hk = heldKeys[k];
		if (hk.used && !hk.turning) continue;
		uint32_t id = (uint32_t)(hk.room << 16 | hk.idx);
		auto it = keySprs.find((int)k);
		if (it == keySprs.end() || it->second.first != id) { keySprs[(int)k] = {id, Sprite()}; it = keySprs.find((int)k); it->second.second.create("key"); it->second.second.play("idle"); }
		Sprite &s = it->second.second;
		float x = hk.px, y = hk.py;
		for (const FBerry &f : berries) if (f.kind == 2 && f.seedIdx == (int)k) { x = f.x; y = f.y; hk.px = x; hk.py = y; }
		if (hk.entering) { s.play("enter"); s.update(DT); }
		else if (s.cur && !s.cur->frames.empty()) { s.frame = hk.sFrame % (int)s.cur->frames.size(); s.shown = s.cur->frames[(size_t)s.frame]; }
		s.scx = s.scy = 1.f + (cosf(hk.wigS) * hk.wigC) * 0.35f; s.rot = hk.rot;
		lightingAdd(x, y, 0xFFFFFFFFu, 1.f, 32.f, 48.f); // Key: VertexLight(White, 1, 32, 48) (its 1 s fade after the lock opened is not ported: the key is gone then)
		s.render(x, y, cx, cy);
	}
}
