// level.cpp - level flow: room loading, transitions, respawn, chapter start.
// (Split out of game.cpp; ported from the decompiled Celeste 1.4.0.0 like the rest.)
// ------------------------------------------------------------------ level flow
#include "game_internal.h"
int nearestSpawn(const Room &r, int px, int py, int *ox, int *oy) {
	if (r.spawns.empty()) return 0;
	long best = -1;
	for (auto &s : r.spawns) {
		long d = (long)(s.first - px) * (s.first - px) + (long)(s.second - py) * (s.second - py);
		if (best < 0 || d < best) { best = d; *ox = s.first; *oy = s.second; }
	}
	return 1;
}

// Level.CameraOffset / Player.CameraAnchor*: set by the room load, CameraOffsetTrigger.OnEnter and CameraTargetTrigger / CameraAdvanceTargetTrigger.OnStay (objects.cpp dispatch)
float lvCamOffX = 0.f, lvCamOffY = 0.f; // Level.CameraOffset
float camAnchorX = 0.f, camAnchorY = 0.f, camAnchorLerpX = 0.f, camAnchorLerpY = 0.f; bool camAnchorIgnoreX = false, camAnchorIgnoreY = false; // Player.CameraAnchor / CameraAnchorLerp / CameraAnchorIgnoreX / CameraAnchorIgnoreY
float f32FromTiles(const EntData &d, size_t i) { uint32_t b = (uint32_t)d.tiles[i] | ((uint32_t)d.tiles[i + 1] << 16); float f; memcpy(&f, &b, 4); return f; } // convert.py f32bits
float clampedMap01(float v, float mn, float mx) { return fmaxf(0.f, fminf((v - mn) / (mx - mn), 1.f)); } // Calc.ClampedMap(val, min, max) with newMin 0, newMax 1
float triggerPositionLerp(const EntData &d, int mode, float cx, float cy) { // Trigger.GetPositionLerp (player.CenterX / CenterY against the trigger's Left/Right/Top/Bottom/Center)
	float l = (float)d.x, r = (float)(d.x + d.w), t = (float)d.y, b = (float)(d.y + d.h), mx = l + d.w / 2.0f, my = t + d.h / 2.0f;
	switch (mode) {
	case 5: return clampedMap01(cx, l, r);   // LeftToRight
	case 6: return clampedMap01(cx, r, l);   // RightToLeft
	case 3: return clampedMap01(cy, t, b);   // TopToBottom
	case 4: return clampedMap01(cy, b, t);   // BottomToTop
	case 1: return fminf(clampedMap01(cx, l, mx), clampedMap01(cx, r, mx)); // HorizontalCenter
	case 2: return fminf(clampedMap01(cy, t, my), clampedMap01(cy, b, my)); // VerticalCenter
	default: return 1.f;                     // NoEffect
	}
}
void camTargetTriggerStay(const EntData &d, float cx, float cy) { // CameraTargetTrigger.OnStay
	if (d.tiles.size() > 2) { std::string flag; for (size_t i = 2; i < d.tiles.size(); i++) flag.push_back((char)d.tiles[i]); if (sessFlags.count(flag)) return; } // DeleteFlag set: no effect
	float lerp = fmaxf(0.f, fminf(f32FromTiles(d, 0) * triggerPositionLerp(d, d.flags & 7, cx, cy), 1.f));
	camAnchorX = d.nx - 160.f; camAnchorY = d.ny - 90.f; // Target = Nodes[0] + offset - (320, 180) * 0.5
	camAnchorLerpX = camAnchorLerpY = lerp;
	camAnchorIgnoreX = (d.flags >> 4) & 1; camAnchorIgnoreY = (d.flags >> 3) & 1; // CameraAnchorIgnoreX = YOnly, IgnoreY = XOnly
}
void camAdvanceTriggerStay(const EntData &d, float cx, float cy) { // CameraAdvanceTargetTrigger.OnStay
	camAnchorX = d.nx - 160.f; camAnchorY = d.ny - 90.f;
	camAnchorLerpX = fmaxf(0.f, fminf(f32FromTiles(d, 0) * triggerPositionLerp(d, d.flags & 7, cx, cy), 1.f));
	camAnchorLerpY = fmaxf(0.f, fminf(f32FromTiles(d, 2) * triggerPositionLerp(d, (d.flags >> 3) & 7, cx, cy), 1.f));
	camAnchorIgnoreX = (d.flags >> 7) & 1; camAnchorIgnoreY = (d.flags >> 6) & 1;
}
void camOffsetTriggerEnter(const EntData &d) { lvCamOffX = f32FromTiles(d, 0) * 48.f; lvCamOffY = f32FromTiles(d, 2) * 32.f; } // CameraOffsetTrigger.OnEnter: Level.CameraOffset = (cameraX * 48, cameraY * 32)
void levelCameraLoad(const Room &r, bool freshPlayer) { // Level.LoadLevel: CameraOffset = (48, 32) * levelData.CameraOffset; a new Player starts with a zero CameraAnchorLerp
	lvCamOffX = lvCamOffY = 0.f;
	for (const EntData &d : r.ents) if (d.type == E_CAMOFFSET) { lvCamOffX += (float)d.w; lvCamOffY += (float)d.h; }
	if (freshPlayer) { plEnforceLevelBounds = true; camAnchorX = camAnchorY = camAnchorLerpX = camAnchorLerpY = 0.f; camAnchorIgnoreX = camAnchorIgnoreY = false; }
}

// Player.CameraTarget (Celeste/Player.cs): position - half view + Level.CameraOffset, state terms, the CameraAnchor lerp, Level bounds clamp (EnforceLevelBounds), CameraLocker lock, Killbox clamp.
// freshRoom: Level.LoadLevel computes the spawn camera with CameraLockMode = None.
void cameraTargetAt(int px, int py, float *tx, float *ty, bool freshRoom) {
	const Room &r = map.rooms[curRoom];
	const Player &p = player;
	float x = px - 160.f, y = py - 90.f;
	if (p.state != StReflectionFall) { x += lvCamOffX; y += lvCamOffYOn ? lvCamOffYSet : lvCamOffY; } // lvCamOffYOn: starjump.cpp drives Level.CameraOffset.Y
	if (p.state == StStarFly) { x += 0.2f * p.spdX; y += 0.2f * p.spdY; }
	else if (p.state == StRedDash) { x += 48 * sgn(p.spdX); y += 48 * sgn(p.spdY); }
	else if (p.state == StSummitLaunch) y -= 64.f;
	else if (p.state == StReflectionFall) y += 32.f;
	if (camAnchorLerpX != 0.f || camAnchorLerpY != 0.f) { // CameraAnchorLerp.Length() > 0
		if (camAnchorIgnoreX && !camAnchorIgnoreY) y = lerpf(y, camAnchorY, camAnchorLerpY);
		else if (!camAnchorIgnoreX && camAnchorIgnoreY) x = lerpf(x, camAnchorX, camAnchorLerpX);
		else if (camAnchorLerpX == camAnchorLerpY) { x = lerpf(x, camAnchorX, camAnchorLerpX); y = lerpf(y, camAnchorY, camAnchorLerpX); }
		else { x = lerpf(x, camAnchorX, camAnchorLerpX); y = lerpf(y, camAnchorY, camAnchorLerpY); }
	}
	if (plEnforceLevelBounds) {
		x = fmaxf((float)r.left(), fminf(x, (float)(r.right() - VIEW_W)));
		y = fmaxf((float)r.top(), fminf(y, (float)(r.bottom() - VIEW_H)));
	}
	{
		int mode = freshRoom ? (int)CLM_None : (camLockOverride ? camLockOverride->mode : camLockMode);
		if (mode != CLM_None) {
			CamLocker c = camLockOverride ? camLockOverride->locker : camLockerNow();
			float &upMax = camLockOverride ? camLockOverrideStore.upMax : camUpwardMaxY;
			if (mode != CLM_BoostSequence) {
				x = fmaxf(x, camX);
				if (c.on) x = fminf(x, fmaxf((float)r.left(), c.x - c.maxX));
			}
			if (mode == CLM_FinalBoss) {
				y = fmaxf(y, camY);
				if (c.on) y = fminf(y, fmaxf((float)r.top(), c.y - c.maxY));
			} else if (mode == CLM_BoostSequence) {
				upMax = fminf(camY + 180.f, upMax);
				y = fminf(y, upMax);
				if (c.on) y = fmaxf(y, fminf((float)(r.bottom() - 180), c.y - c.maxY));
			}
		}
	}
	if (!freshRoom) // Killbox.Collidable entities of the loaded room (a freshly loaded Killbox is not collidable yet)
		for (const Ent &e : ents) if (!e.removed && e.type == E_KILLBOX && e.collidable && p.top() + (py - p.y) < e.b() && p.right() + (px - p.x) > e.l() && p.left() + (px - p.x) < e.r()) y = fminf(y, (float)e.t() - 180.f);
	*tx = x; *ty = y;
}
// Level.GetFullCameraTargetAt: with the player moved to (px, py), the CameraTargetTriggers it overlaps run OnStay and the CameraOffsetTriggers OnEnter (permanent side effects), then Player.CameraTarget
void cameraFullTargetAt(int px, int py, float *tx, float *ty, bool freshRoom) {
	const Room &r = map.rooms[curRoom]; const Player &p = player;
	int l = p.left() + (px - p.x), rr = p.right() + (px - p.x), t = p.top() + (py - p.y), b = p.bottom() + (py - p.y);
	float cx = (l + rr) / 2.0f, cy = (t + b) / 2.0f;
	for (const EntData &d : r.ents) {
		if (d.type != E_CAMTARGETTRIG && d.type != E_CAMOFFTRIG) continue;
		if (!(l < d.x + d.w && rr > d.x && t < d.y + d.h && b > d.y)) continue;
		if (d.type == E_CAMTARGETTRIG) camTargetTriggerStay(d, cx, cy); else camOffsetTriggerEnter(d);
	}
	cameraTargetAt(px, py, tx, ty, freshRoom);
}

static void onRoomEntered() {
	const Room &r = map.rooms[curRoom];
	if (mapIndex == 2 && r.name == "3" && !hasFlag("evil_maddy_intro")) { badelineSeen = true; csBadeline = true; oldsiteIntroStart(); } // CS02_BadelineIntro starts with the room's chaser fixture (re-created by every reload until the flag is set)
	game_log("room %s", r.name.c_str());
	if (!tas.active) return;
	for (auto &v : tas.visited) if (v == r.name) return;
	tas.visited.push_back(r.name);
	if (tas.assisted)
		for (auto &s : tas.syncs)
			if (s.room == r.name && s.frame != tas.cursor) {
				game_log("resync %+d", s.frame - tas.cursor);
				tas.cursor = s.frame;
			}
}

void enterRoom(int idx, bool placeAtSpawn, int spawnNearX, int spawnNearY) { // spawnNear: Level.GetSpawnPoint(nearestTo) when it is not the default (Left, Bottom)
	plat_pages_room(idx); // per-room page residency (a no-op unless the map runs in room mode)
	{ static std::vector<int> next; next.clear(); const Room &a = map.rooms[idx]; // the rooms that touch this one: where the player can go next (-DPAGE_PREFETCH)
		for (int j = 0; j < (int)map.rooms.size(); j++) { const Room &b = map.rooms[(size_t)j]; if (j != idx && b.left() <= a.right() + 8 && b.right() >= a.left() - 8 && b.top() <= a.bottom() + 8 && b.bottom() >= a.top() - 8) next.push_back(j); }
		plat_pages_prefetch_rooms(next.data(), (int)next.size()); }
	levelCanRetry = true; levelSaveQuitDisabled = false; levelPauseLock = false; // Level.LoadLevel
	curRoom = idx;
	const Room &r = map.rooms[idx];
	if (placeAtSpawn) {
		int sx = r.x + 16, sy = r.y + 16;
		if (!r.spawns.empty()) nearestSpawn(r, spawnNearX == INT_MIN ? r.left() : spawnNearX, spawnNearY == INT_MIN ? r.bottom() : spawnNearY, &sx, &sy); // Level.DefaultSpawnPoint: the spawn closest to (Bounds.Left, Bounds.Bottom)
		player.spawn(sx, sy);
		respawnX = sx; respawnY = sy;
		levelCameraLoad(r, true);
		cameraFullTargetAt(player.x, player.y, &camX, &camY, true);
		camUpwardMaxY = camY + 180.f; // Level.LoadLevel: CameraUpwardMaxY = Camera.Y + 180
		playerUpdatesFirst = false;
		pendingSpawnFacing = true;
	} else {
		levelCameraLoad(r, false);
		respawnX = player.x; respawnY = player.y;
		nearestSpawn(r, player.x, player.y, &respawnX, &respawnY);
		playerUpdatesFirst = true;
	}
	cmFromTransition = !placeAtSpawn; windFirst = placeAtSpawn;
	loadRoomEntities();
	cmFromTransition = false;
	if (pendingSpawnFacing) { pendingSpawnFacing = false; applySpawnFacing(!roomIntroTypeAllowsFlip); }
	fxRoomLoaded(placeAtSpawn);
	levelInSpace = map.rooms[curRoom].space; // Level.LoadLevel: InSpace = levelData.Space (+ SpaceController)
	if (placeAtSpawn) { windNewController(); windSetStart(); lightAlpha = roomDark(curRoom) ? darkRoomAlpha : baseLight() + lightAdd; }
	onRoomEntered();
}

// Files that the first frame needing them used to read in the middle of its drawing (an SD card read on the console): read with the map instead, after everything the map
// itself loads (the load's memory peak is unchanged). Nothing of the game state or of any random stream is touched.
static void mapPrewarm() {
	fxFind("util/displacementcircle"); // fx.bin (1.1 MB): grading tables, bloom gradient, displacement circle
	dialogClean("MENU_PAUSE_RETRY");   // the dialog file
	loadPortraits();                    // portraits.txt: the file select portraits and the first dialogue
	rbWarm();                          // the bottom screen's route (<map>.rte) and berry slots (<map>.sb)
	if (mapNames[mapIndex][0] == '7') hudHeightWarm(); // the Summit's height display strings
}

void startMap(int idx, const char *room) {
	plat_load_mark(idx, 0);
	if (idx == 0) assists().DashMode = 0; // LevelLoader: Session.Area.ID == 0 -> Assists.DashMode = Normal
	// The outgoing scene can end during a frozen effect. Its routines no longer run to release these locks.
	levelFrozen = false; cassHold = 0; timeRate = 1.f;
	levelScenePersistClear(); // a new Level: the previous scene's PrologueEndingText / HiresSnow / MiniTextbox are gone
	audioNewSession(); // Level.Begin: a new Session starts from AreaData's AudioState
	mapIndex = idx; coreMode = sessCoreMode = (mapNames[idx][0] == '9') ? 1 : 0; // AreaData.CoreMode of Core is Hot
	fxMapStart();
	sessDreaming = mapNames[idx][0] == '2'; // Session ctor: Dreaming = AreaData.Dreaming (true for the Old Site)
	decoLevelStart(); // a new Level resets TimeActive / WindSineTimer
	roomIntroTypeAllowsFlip = !(!(room && *room) && (mapNames[idx][0] == '6' || mapNames[idx][0] == '7')); // AreaData.IntroType None (Reflection, Summit)
	{ // AreaData.Mode[].Inventory: Prologue (0 dashes), OldSite A (no dream dash), TheSummit (Summit/Epilogue, 2 dashes), Core (2 dashes, NoRefills), else Default
		char a = mapNames[idx][0]; bool aSide = mapNames[idx][1] == '-';
		invDashes = a == '0' ? 0 : (a == '7' || a == '8' || a == '9') ? 2 : 1; // Farewell ('L'): PlayerInventory.Farewell = 1 dash, dream dash (backpack: false is not ported)
		invDreamDash = a != '0' && !(a == '2' && aSide);
		invBackpack = !(a == '0' || a == '7' || a == '8' || a == 'L'); // Prologue / TheSummit (Summit, Epilogue) / Farewell: Backpack = false
		noRefills = (a == '9'); // PlayerInventory.Core: NoRefills (the first Core room switches them back on with NoRefillTriggers)
	}
	checkpointSessionApply(idx); // Session(area, checkpoint)
	oldStatsCapture(idx); // Session.OldStats: the chapter's stats when it was entered
	resumeApplyPending(); // SaveData.CurrentSession: the deserialized Session (resume.cpp)
	prepareAmbience(idx);
	plat_pages_map(idx);
	plat_pages_area(areaOfMap(idx)); // the gameplay atlas pages of this map's area only (tools/convert.py Packer.mask_of)
	plat_pages_phase(1); // the gameplay atlas pages replace the Overworld-only ones (3DS linear heap)
	plat_load_mark(idx, 1);
	if (!loadMap(mapNames[idx])) { plat_load_mark(idx, -1); printf("startMap: loadMap(%s) FAILED\n", mapNames[idx]); return; }
	printf("startMap: %s OK (%d rooms)\n", mapNames[idx], (int)map.rooms.size());
	aniTilesLoad(mapNames[idx]); // AnimatedTiles of the map-wide SolidTiles (<map>.ani)
	decalFxLoad(mapNames[idx]); // Decal behaviours (<map>.dcl)
	plat_load_mark(idx, 2);
	styleLoad(mapNames[idx]); // Level.Background / Foreground = MapData.CreateBackdrops(Style)
	plat_load_mark(idx, 3);
	areaMusicBegin(idx); // AreaData.OnLevelBegin: OldSiteChaseMusicHandler / TempleEndingMusicHandler (audio/area_music.cpp)
	int first = roomAt(0, 0);                              // MapData.StartLevel: the room at (0,0)
	if (room && *room) for (size_t i = 0; i < map.rooms.size(); i++) if (map.rooms[i].name == room) first = (int)i;
	if (first < 0) first = 0;
	{ int nx = INT_MIN, ny = INT_MIN; // Level.LoadLevel: StartPosition = the Checkpoint entity's position + SpawnOffset (its first node) -> GetSpawnPoint(StartPosition)
	  if (!startCheckpoint.empty()) for (const EntData &d : map.rooms[first].ents) if (d.type == E_CHECKPOINT) { nx = d.nx; ny = d.ny; break; }
	  if (resumeSpawnValid) { nx = resumeSpawnX; ny = resumeSpawnY; resumeSpawnValid = false; } // Session.RespawnPoint
	  enterRoom(first, true, nx, ny); }
	if (room && *room) { player.setState(StIntroRespawn); player.respawnLeft = 0.57f; player.justRespawned = true; respawnFlagSet(); wipeInLeft = 1.0f; } // a session started at a given room (tests): Player.IntroTypes.Respawn -> DoScreenWipe (0.5 s)
	else if (idx == 8) { player.setState(StIntroWake); player.introTimer = 188; wipeInLeft = WIPE_ENTRY; } // (5A starts with the CS05 entrance cutscene instead: M3) // AreaData.IntroType = WakeUp (Mirror Temple)
	else if (mapNames[idx][1] == 'X' && !(room && *room)) { player.introWalkDir = 1; player.setState(StIntroWalk); } // C-sides: LevelLoader forces IntroTypes.WalkInRight in CSide mode
	else if (mapNames[idx][0] == '2' && !(room && *room)) { player.setState(StIntroWake); player.introTimer = 189; wipeInLeft = WIPE_ENTRY; } // WakeUp (Old Site)
	else if (!(room && *room) && !getenv("NOINTRO")) { // AreaData.IntroType of the chapter's area (the same for A/B/C sides)
		const char *nm = mapNames[idx];
		char ch = nm[0];
		if (ch == '0' || ch == '3' || ch == '4' || ch == '9') { player.introWalkDir = 1; player.setState(StIntroWalk); wipeInLeft = WIPE_ENTRY; } // WalkInRight
		else if (ch == '8') { player.introWalkDir = -1; player.setState(StIntroWalk); wipeInLeft = WIPE_ENTRY; }                               // WalkInLeft
		else if (ch == '1') { player.setState(StIntroJump); wipeInLeft = WIPE_ENTRY; }                                                       // Jump
	}
	if (wipeInLeft == WIPE_ENTRY) entryWipeStart(); // Level.LoadLevel: intro != Respawn / Fall -> new SpotlightWipe(this, wipeIn: true), FocusPoint = RespawnPoint - Camera.Position
	else if (wipeInLeft > 0) deathWipeStart(true);  // Respawn / Fall: DoScreenWipe(wipeIn: true)
	mapPrewarm();
	plat_load_mark(idx, 4);
}
void game_set_start(int mapIdx, const char *room) { startCheckpoint.clear(); startMapIdx = mapIdx; startRoom = room ? room : ""; }

LevelTransition trans;

static int canTransitionTo(float px, float py) {
	int n = roomAt((int)floorf(px), (int)floorf(py));
	return (n >= 0 && n != curRoom) ? n : -1;
}

static void beginTransition(int n, int dx, int dy) {
	deathsInLevel = 0; // Session.DeathsInCurrentLevel = 0
	trans.oldDashBlocks = 0;
	windRoom = curRoom;
	for (const Ent &e : ents) if (e.type == E_DASHBLOCK && !e.removed) trans.oldDashBlocks++;
	Player &p = player;
	trans.camFromX = camX; trans.camFromY = camY;
	sandwichOnOutBegin(); // TransitionListener.OnOutBegin (after LoadLevel in the decompile, but before the new room's Awake)
	playerCleanUpTriggers(); // Level.TransitionRoutine: player.CleanUpTriggers() (OnLeave of every trigger the player is inside) before the next room loads
	enterRoom(n, false);
	trans.dx = dx; trans.dy = dy; trans.needTarget = true; trans.at = 0; trans.started = false;
	windPending = -1;
	trans.active = true;
}

static void transitionComputeTarget() { // Level.TransitionRoutine's first step: where the player has to walk to (uses the position it has now)
	Player &p = player;
	const Room &r = map.rooms[curRoom];
	int dx = trans.dx, dy = trans.dy;
	// Nearest point in the padded room, with exclusive right/bottom bounds. A diagonal
	// corner entry can start outside the perpendicular axis: marching along dx/dy
	// alone then never enters the room and used to send the player 4096 pixels away.
	int tx = std::clamp(p.x, r.left() + (dx > 0 ? 4 : 0), r.right() - 1 - (dx < 0 ? 4 : 0));
	int ty = std::clamp(p.y, r.top() + (dy > 0 ? 12 : 0), r.bottom() - 1 - (dy < 0 ? 4 : 0));
	trans.toX = tx; trans.toY = ty;
	for (Ent &e : ents) if (e.type == E_WINDTRIGGER && overlap(tx - 4, ty - 11, tx + 4, ty, e.x, e.y, e.x + e.w, e.y + e.h)) { windPending = e.d.flags; break; }
	camLockOverrideStore = CamLockState{CLM_None, camUpwardMaxY, CamLocker()}; camLockOverride = &camLockOverrideStore; // TransitionRoutine: LoadLevel(Transition) already reset CameraLockMode to None; the new room's CameraLockers are Added by the next UpdateLists, after this target is computed
	cameraFullTargetAt(tx, ty, &trans.camToX, &trans.camToY); // Level.GetFullCameraTargetAt(player, playerTo)
	camLockOverride = nullptr; camUpwardMaxY = camLockOverrideStore.upMax; // CameraUpwardMaxY is a Level field: the BoostSequence term writes it
	trans.blockedFrames = 0; trans.needTarget = false;
}

// Player.TransitionTo: move towards the target at 60px/s; true once there
static bool playerTransitionTo() {
	Player &p = player;
	float ex = p.x + p.remX, ey = p.y + p.remY;
	int x = p.x, y = p.y;
	bool blocked = p.moveH(approach(ex, (float)trans.toX, 60 * DT) - ex, false);
	ey = p.y + p.remY;
	blocked |= p.moveV(approach(ey, (float)trans.toY, 60 * DT) - ey, false);
	// A solid can cover the door after the new room loads. Wait for moving solids;
	// only recover after the camera finishes and collisions stop all progress for 15 ticks.
	if (trans.at < 1 || !blocked || x != p.x || y != p.y) trans.blockedFrames = 0;
	else if (++trans.blockedFrames == 15) {
		const Room &r = map.rooms[curRoom];
		if (x < r.left() || x >= r.right() || y < r.top() || y >= r.bottom() || p.collideAt(x, y)) {
			int sx, sy;
			if (nearestSpawn(r, trans.toX, trans.toY, &sx, &sy) && !p.collideAt(sx, sy)) { p.x = sx; p.y = sy; }
		}
		plat_log("blocked transition in %s at %d,%d, recovered at %d,%d\n", r.name.c_str(), x, y, p.x, p.y);
		trans.toX = p.x; trans.toY = p.y;
	}
	p.updateHair();
	playerCarry();
	if (p.x == trans.toX && p.y == trans.toY) {
		p.remX = p.remY = 0; p.spdX = (float)roundEven(p.spdX); p.spdY = (float)roundEven(p.spdY);
		return true;
	}
	return false;
}

// Level.TransitionRoutine: first frame only moves the player, later frames step the camera first
bool roomDark(int room) {
	for (const EntData &d : map.rooms[room].ents) if (d.type == E_DARKROOM) return !sessFlags.count("ignore_darkness_" + map.rooms[room].name);
	return false;
}
float baseLight() { static const float b[8] = {0.05f, 0.05f, 0.15f, 0.15f, 0.1f, 0.15f, 0.2f, 0.05f}; return b[mapIndex & 7]; }
static void finishTransition() { // after the player has arrived: Player.OnTransition
	Player &p = player;
	p.wallSlideTimer = 1.2f; p.jumpGraceTimer = 0; p.forceMoveXTimer = 0;
	p.refillDash(); p.stamina = 110;
	{ int tx = p.x, ty = p.y; // Level.TransitionRoutine: RespawnTargetTrigger the player overlaps overrides the position used to pick the spawn
		for (const Ent &e : ents) if (!e.removed && e.type == E_RESPAWNTARGETTRIG && overlap(p.left(), p.top(), p.right(), p.bottom(), e.x, e.y, e.x + e.w, e.y + e.h)) { tx = e.d.nx; ty = e.d.ny; break; }
		nearestSpawn(map.rooms[curRoom], tx, ty, &respawnX, &respawnY); }
	if (trans.oldDashBlocks) { celesteFreeze(0.05f); } // old room unloaded: DashBlock.Removed freezes
	lightAlpha = trans.lightEnd;
	nextTransitionDuration = 0.65f;
	sessCoreMode = coreMode; // Level.TransitionRoutine: Session.CoreMode = CoreMode
	{ const Room &nr = map.rooms[curRoom]; for (int s = 0; s < 3; s++) psClearRect(s, (float)(nr.left() - 16), (float)(nr.top() - 16), (float)(nr.right() + 16), (float)(nr.bottom() + 16), false); } // Particles / BG / FG.ClearRect(Bounds inflated by 16, inside: false)
	trans.active = false;
}
void updateTransition() {
	decoWindTick();
	bool firstFrame = trans.needTarget;
	if (trans.needTarget) {
		transitionComputeTarget();
		trans.lightStart = lightAlpha; trans.lightEnd = roomDark(curRoom) ? darkRoomAlpha : baseLight() + lightAdd;
		trans.lightWait = trans.lightStart >= 0.75f || trans.lightEnd >= 0.75f;
		trans.preWait = trans.lightEnd > trans.lightStart && trans.lightWait; trans.postWait = false;
	}
	windControllerUpdate(true); // the old controller still runs on the TransitionRoutine's first step; the new room's one is added then
	windRoom = -1;
	if (windPending != -2) windApplyPending();
	for (size_t k = 0; k < ents.size(); k++) { // Tags.TransitionUpdate
		int et = ents[k].type;
		if (ents[k].removed) continue;
		if (et == E_BARRIER || et == E_LIGHTBEAM || et == E_WATERFALL || et == E_BIGWATERFALL || et == E_CLIFFSIDEFLAG || et == E_MOONCREATURE) updateNewEntity((int)k); // + MoonCreature (Tags.TransitionUpdate)
	}
	updateTheos(true); updateTheos(false);
	if (trans.preWait) { // the room gets darker: nothing moves until the lighting has caught up
		if (!firstFrame) { lightAlpha = approach(lightAlpha, trans.lightEnd, 2 * DT); if (lightAlpha == trans.lightEnd) trans.preWait = false; }
		if (trans.preWait) return;
	}
	if (trans.postWait) {
		lightAlpha = approach(lightAlpha, trans.lightEnd, 2 * DT);
		if (lightAlpha != trans.lightEnd) return;
		trans.postWait = false; finishTransition(); return;
	}
	if (trans.started) {
		trans.at = approach(trans.at, 1, DT / nextTransitionDuration);
		sandwichOnOut(trans.at); flingBirdOnOut(trans.at); evilOnOut(trans.at); sandwichUpdate(true); // TransitionListener.OnOut(cameraAt); TransitionUpdate-tagged entities (the leaving lava) update
		if (trans.at > 0.9f) { camX = trans.camToX; camY = trans.camToY; }
		else {
			float e = 1 - powf(1 - trans.at, 3);
			camX = lerpf(trans.camFromX, trans.camToX, e); camY = lerpf(trans.camFromY, trans.camToY, e);
		}
	}
	trans.started = true;
	if (playerTransitionTo() && trans.at >= 1) {
		if (trans.lightEnd < trans.lightStart && trans.lightWait) trans.postWait = true; // the room gets brighter: wait for the lighting
		else finishTransition();
	}
}

void enforceBounds() {
	Player &p = player;
	const Room &r = map.rooms[curRoom];
	float pcx = (float)p.x, pcy = p.y + (p.hbT() + p.hbB()) / 2.0f;
	int n;
	int cl = (int)camX, ct = (int)camY, cr = cl + VIEW_W, cb = ct + VIEW_H; // Level.EnforceBounds: Rectangle((int)Camera.Left, (int)Camera.Top, 320, 180)
	if (camLockMode == CLM_FinalBoss && p.left() < cl) { p.x = cl + 4; p.spdX = 0; if (p.state == StRedDash) p.setState(StNormal); } // player.Left = camera.Left; OnBoundsH()
	else if (p.left() < r.left()) {
		if (p.top() >= r.top() && p.bottom() < r.bottom() && (n = canTransitionTo(pcx - 8, pcy)) >= 0) { beginTransition(n, -1, 0); return; }
		p.x = r.left() + 4; p.spdX = 0; if (p.state == StRedDash) p.setState(StNormal); // player.Left = Bounds.Left; OnBoundsH()
	}
	if (camLockMode == CLM_FinalBoss && p.right() > cr && cr < r.right() - 4) { p.x = cr - 4; p.spdX = 0; if (p.state == StRedDash) p.setState(StNormal); } // player.Right = camera.Right; OnBoundsH()
	else if (theoBlocksRightExit() && p.right() > r.right() - 1) { p.x = r.right() - 1 - 4; } // Level.EnforceBounds: nobody leaves a Theo room to the right without carrying the crystal
	else if (p.right() > r.right()) {
		if (getenv("MVDBG") && frameCounter + 67 >= 1397 && frameCounter + 67 <= 1399) fprintf(stderr, "EB x=%d top=%d bottom=%d rtop=%d rbot=%d can=%d%c", p.x, p.top(), p.bottom(), r.top(), r.bottom(), canTransitionTo(pcx + 8, pcy), 10);
		if (p.top() >= r.top() && p.bottom() < r.bottom() && (n = canTransitionTo(pcx + 8, pcy)) >= 0) { beginTransition(n, 1, 0); return; }
		p.x = r.right() - 4; p.spdX = 0; if (p.state == StRedDash) p.setState(StNormal); // player.Right = Bounds.Right; OnBoundsH()
	}
	if (camLockMode != CLM_None && p.top() < ct) { p.y = ct - p.hbT(); p.spdY = 0; if (p.state == StRedDash) p.setState(StNormal); } // player.Top = camera.Top; OnBoundsV()
	else if (pcy < r.top()) {
		if ((n = canTransitionTo(pcx, pcy - 12)) >= 0) {
			p.spdX = 0;
			if (p.state != StRedDash && p.state != StStarFly) { // BeforeUpTransition
				p.varJumpSpeed = p.spdY = -105; p.setState(p.state == StSummitLaunch ? StIntroJump : StNormal);
				p.autoJump = true; p.autoJumpTimer = 0; p.varJumpTimer = 0.2f;
			}
			p.dashCooldownTimer = 0.2f;
			beginTransition(n, 0, -1); return;
		}
		if (p.top() < r.top() - 24) { p.y = r.top() - 24 - p.hbT(); p.spdY = 0; if (p.state == StRedDash) p.setState(StNormal); } // OnBoundsV()
	}
	if (camLockMode != CLM_None && cb < r.bottom() - 4 && p.top() > cb) { // below the locked view: Invincible bounces off the screen bottom, else Die(Vector2.Zero)
		if (assists().Invincible) { p.sfx("event:/game/general/assist_screenbottom"); p.bounce((float)cb); } else p.die("fell", false);
	}
	else if (p.bottom() > r.bottom() && (n = canTransitionTo(pcx, pcy + 12)) >= 0 && !r.disableDown) { // && !Session.LevelData.DisableDownTransition
		if (!p.collideAt(p.x, p.y + 4)) {
			p.setState(StNormal); p.spdY = fmaxf(0, p.spdY); p.autoJump = false; p.varJumpTimer = 0;
			beginTransition(n, 0, 1);
		}
	} else if (p.top() > r.bottom() && assists().Invincible) { p.sfx("event:/game/general/assist_screenbottom"); p.bounce((float)r.bottom()); }
	else if (p.top() > r.bottom() + 4) p.die("fell", false);
}

bool game_init(bool startLevel) {
	registerGameHooks();
	Audio::Init(); Audio::SetCamera(&camX, &camY); Audio::SetMirrorFlag(&assists().MirrorMode);
	if (!loadAtlas()) return false;
	for (int i = 0; i < A_COUNT; i++) { animPath[i] = findPath(animDefs[i].path); animPathNB[i] = findPath((std::string("nb/") + animDefs[i].path).c_str()); animPathBD[i] = findPath((std::string("bd/") + animDefs[i].path).c_str()); }
	startStarFlyAnim = findPath("startStarFly");
	loadFont();
	loadSpriteBank();
	saveBoot(); // savefile.cpp: load-on-boot (slot 1); the file select screen loads the other slots
	if (!startLevel) { // title boot: warm the files the first menus read
		for (int i = 1; i < LANG_COUNT; i++) langAvailable(i);
		dialogClean("MENU_PAUSE_RETRY"); loadPortraits(); return true;
	}
	startMap(startMapIdx, startRoom.c_str());
	return !map.rooms.empty();
}

bool prevDbg[3];
