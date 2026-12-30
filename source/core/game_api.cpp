// game_api.cpp - the game_* API used by the platform layers: status, debug hooks, reset, snapshots.
// (Split out of game.cpp; ported from the decompiled Celeste 1.4.0.0 like the rest.)
#include "game_internal.h"
void game_status(char *buf, size_t n) {
	if (map.rooms.empty()) { snprintf(buf, n, "menu"); return; }
	const Player &p = player;
	static const char *stn[] = {"normal", "climb", "dash", "swim", "boost", "reddash", "squash", "launch", "pickup", "dream"};
	auto st = [](int s) { return s == 19 ? "feather" : (s >= 0 && s <= 9) ? stn[s] : "?"; };
	snprintf(buf, n, "%s room %-4s pos %d,%d\nspd %.0f,%.0f %s %s dash%d st%.0f\nTAS frame %d%s draws %d hair %d,%d,%d",
	         map.name.c_str() + 2, map.rooms[curRoom].name.c_str(), p.x, p.y, p.spdX, p.spdY,
	         p.dead ? "dead" : st(p.state), p.onGround ? "gnd" : "air", p.dashes, p.stamina,
	         tas.cursor, tas.active ? "" : " (off)", drawCalls, (int)p.hcR, (int)p.hcG, (int)p.hcB);
}
const char *game_room_name() { return map.rooms.empty() ? "" : map.rooms[curRoom].name.c_str(); }
int game_room_index() { return curRoom; }
bool game_player_dead() { return player.dead; }

void game_debug_fxmask(int m) {
#ifdef CELESTE_DEBUG
	fxDbgMask = m;
#else
	(void)m;
#endif
}
void game_debug_fxapprox(int m) {
#ifdef CELESTE_DEBUG
	fxDbgApprox = m;
#else
	(void)m;
#endif
}
void game_debug_teleport(int x, int y) {
	int r = roomAt(x, y - 1);
	if (r >= 0) curRoom = r;
	player.spawn(x, y);
	loadRoomEntities();
}

void game_save_flush() { saveFlush(); }
// Save slots (sdmc:/3ds/celeste3ds/save<N>.bin): 0..2 SaveData (profile.cpp), 9 Settings (settings.cpp), 10 button bindings (settings.cpp), 11 language (ui.cpp), 12 Stats (profile.cpp),
// 20..22 SaveData.CurrentSession of slot 0..2 (resume.cpp). Every slot is one file: two settings sharing a number overwrite each other.
// FileErrorOverlay Try Again (UserIO.SaveRoutine do { BeforeSave; Serialize; SaveThread } while (menu.TryAgain)): the save functions of the failed slots run again, so the data is
// serialized from the current state; a write that fails again raises the overlay again. A profile save also writes the CurrentSession (resumeWrite), so that slot is not written twice.
void saveRedo(const std::vector<int> &slots) {
	bool file = false;
	for (int s : slots) if (s == profSlot) file = true;
	for (int s : slots) {
		if (s >= 0 && s < PROF_SLOTS) { if (s == profSlot) profileSave(); }
		else if (s == SETTINGS_SLOT) settingsSave();
		else if (s == BINDS_SLOT) bindsSave();
		else if (s == LANG_SLOT) langSave();
		else if (s == STATS_SLOT) { statsDirty = true; statsStore(); }
		else if (s == RES_SLOT_BASE + profSlot) { if (!file) resumeWrite(); }
	}
}
void levelSoundsEnd() {
	lightningAmbienceStop();
	goldenSnapshotEnd();
	bridgeStopCollapseLoop();
	for (SandLava &s : slv) s.loopSfx.Stop();
	Audio::RoomSourcesClear(); // Includes the red booster's looping entity sound.
	Audio::SetAltMusic(nullptr);
}
void game_reset() {
	levelSoundsEnd();
	csRunning = false; csCamFree = false; csFadeAlpha = csFlashAlpha = csWipeLeft = 0; pcReset(); csSides.clear(); goneEnts.clear(); berryClearAll(); sessionReset(); heldKeys.clear(); sessFlags.clear(); sessCounters.clear(); particlesClearAll(); darkRoomAlpha = 0.75f; zoomResetState(); lvScreenPadding = 0.f; csForceInputOn = false; lvlVisited.clear(); chaseClear(); talkOwner = -1; talkUiClear(); csNpc = 0; csBadeline = badelineSeen = csEnd2 = false; frameCounter = 0; deathCount = 0; freezeTimer = 0; trans.active = false; tas.active = false;
	logHead = logCount = 0;
	startMap(startMapIdx, startRoom.c_str());
}
int game_rooms_visited() { return (int)tas.visited.size(); }
int game_frame() { return frameCounter; }

// ------------------------------------------------------------------ state snapshots (harness resync search)
struct Snapshot {
	Player player; std::vector<Ent> ents; Buttons input; decltype(trans) tr;
	std::deque<Tween> tweens; std::deque<Coro> coros; // component pools (coroutine frames cannot be copied)
	float freezeTimer, camX, camY; int curRoom, respawnX, respawnY, frameCounter, deathCount, tasCursor;
	bool playerUpdatesFirst, tasActive; std::vector<std::string> visited;
};
void *game_snapshot() {
	Snapshot *s = new Snapshot;
	s->player = player; s->ents = ents; s->input = input; s->tr = trans; s->tweens = tweens; s->coros = coros;
	s->freezeTimer = freezeTimer; s->camX = camX; s->camY = camY; s->curRoom = curRoom;
	s->respawnX = respawnX; s->respawnY = respawnY; s->frameCounter = frameCounter; s->deathCount = deathCount;
	s->tasCursor = tas.cursor; s->tasActive = tas.active; s->playerUpdatesFirst = playerUpdatesFirst; s->visited = tas.visited;
	return s;
}
void game_restore(void *p) {
	Snapshot *s = (Snapshot *)p;
	player = s->player; ents = s->ents; input = s->input; trans = s->tr; tweens = s->tweens; coros = s->coros;
	freezeTimer = s->freezeTimer; camX = s->camX; camY = s->camY; curRoom = s->curRoom;
	respawnX = s->respawnX; respawnY = s->respawnY; frameCounter = s->frameCounter; deathCount = s->deathCount;
	tas.cursor = s->tasCursor; tas.active = s->tasActive; playerUpdatesFirst = s->playerUpdatesFirst; tas.visited = s->visited;
}
void game_snapshot_free(void *p) { delete (Snapshot *)p; }
bool game_transitioning() { return trans.active; }
void game_debug_dreamdash(bool on) { invDreamDash = on; }
void game_debug_scene(const char *name) { // autorun `scene <name>` (debug builds): jump to a scene that needs the whole chapter to reach
	if (!strcmp(name, "summitvignette")) { selChap = 7; selSide = 0; summitVignetteBegin(); } // LevelEnter: fresh Summit A start
	else if (!strncmp(name, "dlg:", 4)) { dialogLoad(name + 4); } // autorun `scene dlg:<KEY>`: open that dialogue in a textbox (smoke test of portraits / their demand-loaded pages)
	else if (!strcmp(name, "picoconsole")) { for (size_t i = 0; i < map.rooms.size(); i++) for (const EntData &d : map.rooms[i].ents) if (d.type == E_PICOCONSOLE) { enterRoom((int)i, true); game_debug_teleport(d.x - 4, d.y - 1); return; } } // 3A: next to the PicoConsole
	else if (!strcmp(name, "pico8")) { pico8Unlock(); p8Begin(); }                              // the PICO-8 Emulator scene (pico8.cpp), as the main menu button would enter it
	else if (!strcmp(name, "credits")) ccStart();                                              // AreaComplete confirm on the Summit
	else if (!strcmp(name, "epilogue") || !strcmp(name, "prologuebird")) {                     // enter the room holding the trigger and teleport onto it
		for (size_t i = 0; i < map.rooms.size(); i++) for (const EntData &d : map.rooms[i].ents) {
			if (!strcmp(name, "epilogue") && d.type == E_EVENTTRIG && entString(d) == "ch8_door") { enterRoom((int)i, true); game_debug_teleport(d.x + d.w / 2, d.y + d.h - 1); return; }
			if (!strcmp(name, "prologuebird") && d.type == E_BIRD && (d.flags & 15) == 1) { enterRoom((int)i, true); game_debug_teleport(d.x - 24, d.y - 15); return; }
		}
	}
}
void game_debug_fit(int m) { settingsLoad(); settings.ScreenFit = (uint8_t)(m & 3); } // autorun : set the top-screen fit without saving
int game_screen_fit() { settingsLoad(); return settings.ScreenFit < 4 ? settings.ScreenFit : 0; }
void game_debug_play() { uiMode = UI_PLAY; } // the autorun `start` leaves the title/menu UI
void game_debug_heart() { // host script: heart (spawn a HeartGem 40 px right of the player, like ForsakenCitySatellite does)
	uiMode = UI_PLAY;
	Ent h{}; h.type = E_HEART; h.d.type = E_HEART; h.x = player.x; h.y = player.y - 30; h.w = h.h = 0; h.counter = 0; h.collidable = false;
	ents.push_back(h);
}
void game_debug_heartnow() { game_debug_heart(); ents.back().x = player.x; ents.back().y = player.y - 8; ents.back().collidable = true; fhCollect((int)ents.size() - 1); } // host / autorun: collect a HeartGem at once (no dash)
void game_debug_csidepc() { sess.unlockedCSide = true; returnToMap(); } // autorun: return to the map with the C-side postcard pending
void game_debug_eyeball() { for (size_t i = 0; i < ents.size(); i++) if (ents[i].type == E_BIGEYEBALL && !ents[i].removed && ents[i].collidable) { eyeballTrigger((int)i); return; } } // host script: eyeball (the crystal-hits-the-eye OnHoldable trigger, without carrying the crystal there)
void game_debug_assist(int assistMode, int variantMode, int mask, int speed) { // host script: assist <assist> <variant> <hex mask> <speed>: Invincible 1, DashAssist 2, InfiniteStamina 4, 360 8, InvisibleMotion 0x10, NoGrabbing 0x20, LowFriction 0x40, SuperDashing 0x80, Hiccups 0x100, dashes two 0x200 / infinite 0x400, MirrorMode 0x800
	prof.assistMode = (uint8_t)assistMode; prof.variantMode = (uint8_t)variantMode; Assists &a = prof.assists; a = Assists();
	a.Invincible = (mask & 1) != 0; a.DashAssist = (mask & 2) != 0; a.InfiniteStamina = (mask & 4) != 0; a.ThreeSixtyDashing = (mask & 8) != 0; a.InvisibleMotion = (mask & 0x10) != 0; a.NoGrabbing = (mask & 0x20) != 0;
	a.LowFriction = (mask & 0x40) != 0; a.SuperDashing = (mask & 0x80) != 0; a.Hiccups = (mask & 0x100) != 0; a.PlayAsBadeline = (mask & 0x1000) != 0; plBdNext = a.PlayAsBadeline != 0; plBdPending = true; /* the pause menu's ResetSpriteNextFrame */ a.MirrorMode = (mask & 0x800) != 0; a.DashMode = (mask & 0x400) ? 2 : (mask & 0x200) ? 1 : 0; a.GameSpeed = (int16_t)(speed ? speed : 10);
	assistModeChecks();
}
void game_debug_hearts(int n) { for (int i = 0; i < PROF_AREAS; i++) prof.area[i].heart = i < n ? 1 : 0; } // host script: hearts N (SaveData.TotalHeartGems = N)
void game_debug_cam(char *buf, size_t n) { snprintf(buf, n, "room %s player %d,%d cam %.2f,%.2f offset %.1f,%.1f anchor %.1f,%.1f lerp %.3f,%.3f ign %d,%d", map.rooms[curRoom].name.c_str(), player.x, player.y, camX, camY, lvCamOffX, lvCamOffY, camAnchorX, camAnchorY, camAnchorLerpX, camAnchorLerpY, camAnchorIgnoreX, camAnchorIgnoreY); } // host script: cam
void game_debug_breathing() { bmgStart(true, nullptr); } // test hook: the BreathingMinigame (script command `breathing`)
void game_debug_flag(const char *name) { if (name[0] == '-') sessFlags.erase(name + 1); else sessFlags.insert(name); } // test hook: Session.SetFlag (script command flag NAME; flag -NAME clears it)
void game_debug_fx(int pass, int on) { if (pass >= 0 && pass < FXP_COUNT) fxPassSet(pass, on != 0); } // test hook: an effect switch (script command `fx PASS 0|1`)
void game_debug_state(int st) { player.setState(st); } // test hook: enter a player state (script command `state N`)
void game_debug_cassfly(int tx, int ty) { player.startCassetteFly((float)tx, (float)ty, (float)(player.x + tx) * 0.5f, (float)std::min(player.y, ty) - 40.f); }
void game_debug_nudge(int dx, int dy) { player.x += dx; player.y += dy; }
void game_state_line(char *buf, size_t n) {
	const Player &p = player;
	snprintf(buf, n, "%d %s %d %d %.6g %.6g %.6g %.6g %d %d %d", tas.cursor, map.rooms[curRoom].name.c_str(), p.x, p.y,
	         p.remX, p.remY, p.spdX, p.spdY, (p.dead && p.deathGone) ? -1 : (p.dead ? p.preDeathState : p.state), p.dashes, (freezeTimer > 0 || trans.active) ? 1 : 0);
}
void game_debug_cassdone() { cassDone = true; }
void game_debug_rooms() { for (const Room &r : map.rooms) printf("%s %d,%d %dx%d\n", r.name.c_str(), r.x, r.y, r.w, r.h); } // host: LISTROOMS=1
void game_debug_setrem(float rx, float ry) { player.remX = rx; player.remY = ry; }
void game_debug_tiles(int x0, int y0, int x1, int y1) {
	for (int y = y0; y < y1; y += 8) { for (int x = x0; x < x1; x += 8) putchar(solidTile(x / 8 - (x < 0 && x % 8), (int)floorf(y / 8.0f)) ? '#' : '.'); putchar('\n'); }
}
