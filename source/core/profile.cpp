// SaveData / Session stats, strawberries (Strawberry + Leader + Follower) and the strawberry HUD counter.
// Persisted per slot through plat_save_read/plat_save_write (sdmc:/3ds/celeste3ds/save<N>.bin on the 3DS).
// Included before ui/pause.cpp; the draw helpers for the counter live in ui.cpp (hudRender).
#include "game_internal.h"

// ------------------------------------------------------------------ SaveData
   // debounced autosave (defined below)
Profile prof;
// sizeof(Profile) is 12088 bytes and the main thread stack is libctru's default 32 KB (the rsf StackSize does not size it): a Profile local, or the temporary of `x = Profile()`, is a 12 KB
// stack frame. loadSlots -> profileSlotState -> profileParse stacked three of them (24 KB + 12 KB) and overflowed the stack on the file select (hardware crash, build 241). Defaults are copied
// from this never-modified object and the parse / probe scratch Profiles are statics (single threaded).
static Profile kProfDefault;
int profSlot = 0;
bool profLoaded = false;
static bool goldRespawnFromSave = false;
// UserIO.SaveHandler: a failed write raises FileErrorOverlay(Save) (fileerror.cpp); Try Again runs the slot's save function again (saveRedo, game.cpp). Deletes (size 0) do not raise it.
 // fileerror.cpp
bool saveWrite(int slot, const void *data, size_t size) { // the profile / session / settings writes go to the background writer; a failure comes back through saveFailPoll
	if (!size) { plat_save_write(slot, data, size); return true; }
	return plat_save_write_async(slot, data, size);
}
static void saveFailPoll() { int s; while ((s = plat_save_take_failed()) >= 0) fileErrorSaveFailed(s); } // UserIO.SaveRoutine result, a few frames after the request
// Celeste.Stats / Celeste.Stat: the platform stats (Steam on the PC build) kept locally, there being no Steam on the 3DS. Save slot 12 holds the seven counters; Stats.Increment bumps
// one, Stats.Store writes them (profileSave: every LevelExit; the PICO-8 Emulator.End). Older builds stored only the three PICO-8 counters in this slot ("P8ST"): read once and migrated.
const char *const statNames[STAT_COUNT] = {"DEATHS", "DASHES", "BERRIES", "GOLDBERRIES", "PICO_DEATHS", "PICO_COMPLETES", "PICO_BERRIES"};
StatsRec statsRec; bool statsLoaded = false, statsDirty = false;
static uint32_t statsCrc(const uint8_t *d, size_t n) { uint32_t h = 2166136261u; for (size_t i = 0; i < n; i++) h = (h ^ d[i]) * 16777619u; return h; }
void statsLoad() { // Stats.MakeRequest
	if (statsLoaded) return; statsLoaded = true;
	size_t n = 0; uint8_t *d = plat_save_read(STATS_SLOT, &n); if (!d) return;
	if (n == sizeof(StatsRec)) { StatsRec s; memcpy(&s, d, sizeof s); if (!memcmp(s.magic, "STAT", 4) && s.crc == statsCrc((const uint8_t *)&s, offsetof(StatsRec, crc))) statsRec = s; }
	else if (n == 20 && !memcmp(d, "P8ST", 4)) { uint32_t o[5]; memcpy(o, d, 20); if (o[4] == statsCrc(d, 16)) { statsRec.v[STAT_PICO_BERRIES] = o[1]; statsRec.v[STAT_PICO_COMPLETES] = o[2]; statsRec.v[STAT_PICO_DEATHS] = o[3]; statsDirty = true; } } // P8ST: magic, berries, completes, deaths, crc
	free(d);
}
void statsIncrement(Stat stat, int increment) { statsLoad(); statsRec.v[stat] += (uint32_t)increment; statsDirty = true; } // Stats.Increment
uint32_t statsLocal(Stat stat) { statsLoad(); return statsRec.v[stat]; } // Stats.Local (the page shows this: there is no global tally without Steam)
void statsStore() { // Stats.Store
	if (!statsDirty || tas.active) return; statsDirty = false;
	StatsRec s = statsRec; s.crc = statsCrc((const uint8_t *)&s, offsetof(StatsRec, crc)); saveWrite(STATS_SLOT, &s, sizeof s);
}
// A slot whose file EXISTS but cannot be read or fails the load checks is write-protected: profileSave / resumeWrite / resumeClear never touch it, so the original file is never overwritten
// (the player deletes it from the file select, which first keeps a copy as save<N>.bin.bad). Bit = slot.
static unsigned profBadMask = 0;
bool profBad(int slot) { return slot >= 0 && slot < 32 && ((profBadMask >> slot) & 1u); }
void profBadSet(int slot, bool bad) { if (slot < 0 || slot >= 32) return; if (bad) profBadMask |= 1u << slot; else profBadMask &= ~(1u << slot); }      // the loaded file carries a golden death position (goldenRespawn)

void profileReset() { prof = kProfDefault; goldRespawnFromSave = false; }
uint32_t profCrc(const uint8_t *d, size_t n) { // FNV-1a 32, n excludes the trailing crc word
	uint32_t h = 2166136261u;
	for (size_t i = 0; i < n; i++) h = (h ^ d[i]) * 16777619u;
	return h;
}
// Magic + exact size + version + payload CRC: any mismatch (truncated file, torn write, corruption)
// keeps the in-memory defaults - loading never crashes the game.
static bool profileV2(const Profile &p) { return p.version == PROF_VERSION && p.crc == profCrc((const uint8_t *)&p, offsetof(Profile, crc)); }
// A file written before AreaExtra/poem existed is the same layout up to `extra` followed by its crc over that prefix.
bool profileParse(const uint8_t *d, size_t n, Profile &out) {
	const size_t prefix = offsetof(Profile, pad4) + sizeof out.pad4, oldSize = (prefix + 4 + 7) & ~(size_t)7; // the first layout: prefix, crc, padded to its 8 byte alignment
	if (n < prefix + 4 || memcmp(d, "CLST", 4)) return false;
	if (n == sizeof(Profile)) { memcpy(&out, d, sizeof out); return profileV2(out); }
	if (n == ((offsetof(Profile, meta) + 4 + 7) & ~(size_t)7)) { // saved before `meta` existed (the crc sat where meta is now)
		uint32_t crc; memcpy(&crc, d + offsetof(Profile, meta), 4);
		if (crc != profCrc(d, offsetof(Profile, meta))) return false;
		out = kProfDefault; memcpy(&out, d, offsetof(Profile, meta)); out.version = PROF_VERSION;
		return true;
	}
	if (n == ((offsetof(Profile, totals) + 4 + 7) & ~(size_t)7)) { // saved before `totals` existed (the crc sat where totals is now): all counters 0
		uint32_t crc; memcpy(&crc, d + offsetof(Profile, totals), 4);
		if (crc != profCrc(d, offsetof(Profile, totals))) return false;
		out = kProfDefault; memcpy(&out, d, offsetof(Profile, totals)); out.version = PROF_VERSION;
		return true;
	}
	if (n == ((offsetof(Profile, assists) + 4 + 7) & ~(size_t)7)) { // saved before `assists` existed (the crc sat where assists is now): Assists.Default
		uint32_t crc; memcpy(&crc, d + offsetof(Profile, assists), 4);
		if (crc != profCrc(d, offsetof(Profile, assists))) return false;
		out = kProfDefault; memcpy(&out, d, offsetof(Profile, assists)); out.version = PROF_VERSION;
		return true;
	}
	if (n == offsetof(Profile, ckpt) + 4) { // saved before `ckpt` existed (the crc sat right after sflags), or before `sflags` too (the crc sat where sflags is now)
		uint32_t crc; memcpy(&crc, d + offsetof(Profile, ckpt), 4);
		if (crc == profCrc(d, offsetof(Profile, ckpt))) { out = kProfDefault; memcpy(&out, d, offsetof(Profile, ckpt)); out.version = PROF_VERSION; return true; }
		memcpy(&crc, d + offsetof(Profile, sflags), 4);
		if (crc != profCrc(d, offsetof(Profile, sflags))) return false;
		out = kProfDefault; memcpy(&out, d, offsetof(Profile, sflags)); out.version = PROF_VERSION;
		return true;
	}
	if (n == oldSize) {
		uint32_t crc; memcpy(&crc, d + prefix, 4);
		if (crc != profCrc(d, prefix)) return false;
		out = kProfDefault; memcpy(&out, d, prefix);
		return out.version == PROF_VERSION;
	}
	return false;
}
  // overworld.cpp / ui.cpp
static void profileAfterInitialize() { // SaveData.AfterInitialize: if (string.IsNullOrEmpty(TheoSisterName)) TheoSisterName = Dialog.Clean("THEO_SISTER_NAME"), the alternative when the file's name contains it
	if (!prof.meta.theoSister[0]) {
		std::string t = dialogClean("THEO_SISTER_NAME"), nm = prof.name;
		auto low = [](std::string s) { for (char &c : s) c = (char)tolower((unsigned char)c); return s; };
		if (!t.empty() && low(nm).find(low(t)) != std::string::npos) t = dialogClean("THEO_SISTER_ALT_NAME");
		snprintf(prof.meta.theoSister, sizeof prof.meta.theoSister, "%s", t.c_str());
	}
}
bool profileLoad(int slot) {
	profSlot = slot; profileReset(); profLoaded = true;
	size_t n = 0; uint8_t *d = plat_save_read(slot, &n);
	if (!d) { // no file (a new slot), or a file that cannot be read (unreadable / empty): the second is a damaged slot, never "new"
		profBadSet(slot, plat_save_exists(slot));
		return false;
	}
	bool ok = profileParse(d, n, prof);
	if (ok) for (const AreaSave &ar : prof.area) if (ar.goldDied) { goldRespawnFromSave = true; break; }
	if (ok) assistModeChecks(); // SaveData.AssistModeChecks
	if (ok) profileAfterInitialize(); // SaveData.AfterInitialize: TheoSisterName
	cheatRefresh();
	if (!ok) profileReset(); // parse failure (UserIO.Load returns null): the in-memory defaults are only a stand-in; the slot is write-protected. No overlay: the original shows such a file
	                         // as a corrupted slot in the file select (OuiFileSelectSlot corrupted: true), FileErrorOverlay(Load) is only for UserIO.Open failing
	profBadSet(slot, !ok);
	free(d);
	return ok;
}
 // resume.cpp: SaveData.CurrentSession rides along with every save
   // levelenter.cpp
void profileSave() {
	if (!profLoaded || tas.active) return; // benchmark/movie playback never writes device saves
	if (profBad(profSlot)) return; // the slot's file is damaged: never overwritten
	saveIconShow(); // UserIO.SaveHandler: SaveLoadIcon.Show / Hide around the write
	prof.version = PROF_VERSION;
	prof.meta.lastSave = ((uint64_t)time(nullptr) + 62135596800ull) * 10000000ull; snprintf(prof.meta.version, sizeof prof.meta.version, "%s", "1.4.0.0"); // SaveData.LastSave = DateTime.Now (.NET ticks); BeforeSave: Version
	prof.crc = profCrc((const uint8_t *)&prof, offsetof(Profile, crc));
	saveWrite(profSlot, &prof, sizeof prof);
	statsStore(); // LevelExit: Stats.Store
	resumeWrite();
}
bool profileSlotExists(int slot, Profile *out) {
	size_t n = 0; uint8_t *d = plat_save_read(slot, &n);
	if (!d) return false;
	static Profile p; // not a local: 12 KB (see kProfDefault)
	bool ok = profileParse(d, n, p);
	if (ok && out) *out = p;
	free(d);
	return ok;
}
void profileDelete(int slot) { if (profBad(slot)) { plat_save_quarantine(slot); profBadSet(slot, false); } /* a damaged file is kept as .bad and the previous save as .bak.bad (UserIO.Delete leaves Backups) */ plat_save_write(slot, nullptr, 0); plat_save_write(20 + slot, nullptr, 0); /* resume.cpp RES_SLOT_BASE: the slot's CurrentSession */ }

// ------------------------------------------------------------------ debounced autosave
// Frequent events (strawberry collect, death) mark the profile dirty and flush through
// saveTickTelemetry every SAVE_DEBOUNCE seconds; rare key events (heart, cassette, chapter
// complete, slot delete/rename) call profileSave immediately. Movie/TAS benchmark runs never
// dirty the profile (snapshots are local files? no: the harness runs with CELESTE_SAVEDIR unset,
// and the 3DS SELECT+Y bench passes through the same gates), so simulation state is untouched.
static const float SAVE_DEBOUNCE = 2.0f;
static bool saveDirty = false; static float saveDebounce = 0;
// tas.active playback (3DS SELECT+Y benchmark, verify.sh movies, resync search) never touches the
// save file: its deaths/collects must leave the split field exactly as the harness set it up.
void saveDirtyMark() { if (tas.active || saveDirty) return; saveDirty = true; saveDebounce = SAVE_DEBOUNCE; }
void saveTickTelemetry() { saveFailPoll(); if (!saveDirty || tas.active || !profLoaded) return; if ((saveDebounce -= DT) > 0) return; saveDirty = false; saveDebounce = 0; profileSave(); } // engine-frame clock
void saveFlush() { if (saveDirty && !tas.active && profLoaded) { saveDirty = false; saveDebounce = 0; profileSave(); } }

AreaSave &areaSave(int mapIdx) { return prof.area[(mapIdx < 0 ? mapIndex : mapIdx) % PROF_AREAS]; }
bool checkStrawberry(uint32_t id) { // SaveData.CheckStrawberry
	AreaSave &a = areaSave(); for (int i = 0; i < a.nBerries; i++) if (a.berries[i] == id) return true; return false;
}
static void addStrawberry(uint32_t id, bool golden) { // SaveData.AddStrawberry (golden tally in TotalGoldenStrawberries)
	AreaSave &a = areaSave();
	if (checkStrawberry(id)) { statsIncrement(golden ? STAT_GOLDBERRIES : STAT_BERRIES); return; } // Stats.Increment sits after the Contains check, so it counts a repeat collect too
	if (a.nBerries < PROF_BERRIES) {
		a.berries[a.nBerries++] = id;
		if (golden && a.nGolden < PROF_GOLDENS) a.goldens[a.nGolden++] = id;
	}
	prof.totalBerries++; if (golden) prof.totalGolden++;
	statsIncrement(golden ? STAT_GOLDBERRIES : STAT_BERRIES);
}
// SaveData.Poem: AreaData.Mode[].PoemID of the A and B side of each chapter (the C sides and the Prologue/Epilogue have none)
const char *const poemIds[PROF_POEMS] = {"fc", "fcr", "os", "osr", "cr", "crr", "cs", "csr", "t", "tr", "tf", "tfr", "ts", "tsr", "mc", "mcr"};
 // ui.cpp: SaveData.RegisterPoemEntry(AreaData.Mode[mode].PoemID of the running map)
static int areaBerryCount(int mapIdx) { return areaSave(mapIdx).nBerries; }

// ------------------------------------------------------------------ Session
SessionStats sess;
bool lvTimerStarted = false, lvTimerStopped = false; // Level.TimerStarted / TimerStopped
void sessUpdateLevelStartDashes() { sess.dashesAtLevelStart = sess.dashes; } // Session.UpdateLevelStartDashes
void countJump() { prof.totals.jumps++; } void countWallJump() { prof.totals.wallJumps++; } void countDash() { prof.totals.dashes++; sess.dashes++; statsIncrement(STAT_DASHES); } // SaveData.TotalJumps / TotalWallJumps / TotalDashes (+ Session.Dashes)
 // Engine.RawDeltaTime * 10,000,000
void sessionReset() { sess = SessionStats(); lvTimerStarted = lvTimerStopped = false; }
 // ui.cpp: Level.UpdateTime
void sessLevelLoadHook(bool fromTransition) { // Level.LoadLevel / TransitionTo bookkeeping: TimerStopped = false, FirstLevel = false on a transition, FurthestSeenLevel
	lvTimerStopped = false;
	if (fromTransition) sess.firstLevel = false;                            // TransitionTo: Session.FirstLevel = false
	const std::string &nm = map.rooms[curRoom].name;
	if (!lvlVisited.count(nm)) sess.furthest = nm;                          // LoadLevel: if (!Session.LevelFlags.Contains(name)) FurthestSeenLevel = name
}
void sessReloadHook() { // Level.Reload (after a death): the first room's timer / deaths reset, Session.Dashes = DashesAtLevelStart
	if (sess.firstLevel && sess.berries.empty() && !sess.cassette && !sess.heart && !sess.hitCheckpoint) { sess.time = 0; sess.deaths = 0; lvTimerStarted = false; }
	sess.dashes = sess.dashesAtLevelStart;
}
static void sessionGoldenDeath(); // FBerry ledger below
void sessionDied() { deathsInLevel++; sess.deaths++; prof.totalDeaths++; areaSave().deaths++; statsIncrement(STAT_DEATHS); saveDirtyMark(); sessionGoldenDeath(); }
void fmtTime(uint64_t ticks, char *out, size_t n, bool hours) { // TimeSpan -> m:ss.fff / h:mm:ss.fff
	uint64_t ms = ticks / 10000, s = ms / 1000; ms %= 1000;
	uint64_t h = s / 3600, m = (s / 60) % 60; s %= 60;
	if (hours && h) snprintf(out, n, "%llu:%02llu:%02llu.%03llu", (unsigned long long)h, (unsigned long long)m, (unsigned long long)s, (unsigned long long)ms);
	else snprintf(out, n, "%llu:%02llu.%03llu", (unsigned long long)(h * 60 + m), (unsigned long long)s, (unsigned long long)ms);
}

// ------------------------------------------------------------------ Leader / Follower strawberries
// A following berry leaves its room entity (the room entity is hidden while it follows) and lives in `berries` until it is collected or the
// player dies (Player.Die -> Leader.LoseFollowers -> OnLoseLeader: it flies back to its start; it is never marked collected).
std::vector<FBerry> berries;           // followers + berries in their collect / return animations
std::vector<std::pair<float, float>> pastPoints; // Leader.PastPoints
static float leaderTime = 0;                  // Scene.TimeActive for the OnInterval(0.02f) gate
static int berryCollectIndex = 0; static float berryCollectResetTimer = 0; // Player.StrawberryCollectIndex / ResetTimer
float hudBerryWait = 0, hudBerryUpdate = 0, hudLerp = 0, hudShown = 0; int hudAmount = 0; float hudFlash = 0, hudWiggle = 0;
std::vector<Popup> popups;

 // seeds.cpp
static bool sessGoldTrigger = false; // Player.CollideCheck<GoldBerryCollectTrigger>
static bool berryIsFollowing(int room, int idx) { for (const FBerry &b : berries) if (b.room == room && b.idx == idx) return true; return false; }
static int followerIndex(const FBerry &b) { int n = 0; for (const FBerry &o : berries) { if (&o == &b) return n; if (o.following) n++; } return -1; }
static bool berrySafeGround() { const Player &p = player; return p.state != StDreamDash && (p.onGround || p.state == StSwim); }

void berryLoseFollowers() { // Leader.LoseFollowers: every follower runs OnLoseLeader (return home after 0.15 s)
	for (FBerry &b : berries) if (b.following && b.kind == 1) { b.following = false; seedOnLose(b.seedIdx); } // StrawberrySeed.OnLoseLeader: ReturnRoutine
	for (size_t k = 0; k < berries.size(); k++) if (berries[k].kind == 1 || berries[k].kind == 2) { berries.erase(berries.begin() + (long)k); k--; } // keys: re-added to the new Leader on respawn (Level.LoadLevel: Session.Keys)
	for (FBerry &b : berries) if (b.following) {
		if (b.noReturn) { b.following = false; b.detached = true; continue; } // Strawberry.OnLoseLeader: ReturnHomeWhenLost = false, it stays where it is
		b.following = false; b.returning = true; b.retDelay = 0.15f; b.retT = 0;
		float dx = b.sx - b.x, dy = b.sy - b.y, d = sqrtf(dx * dx + dy * dy);
		float nx = d > 0 ? dx / d : 0, ny = d > 0 ? dy / d : 0;
		float side = (rand() & 1) ? 1.f : -1.f;
		float m = fminf(fmaxf((d - 16) / (120 - 16), 0.f), 1.f) * (96 - 16) + 16; // Calc.ClampedMap(d, 16, 120, 16, 96)
		b.cx = b.sx + nx * 16 + (-ny) * m * side; b.cy = b.sy + ny * 16 + nx * m * side; // control = start + dir*16 + perp*m*sign
		b.fx0 = b.x; b.fy0 = b.y; b.retDur = fmaxf(d / 100.f, 0.4f);
	}
	pastPoints.clear();
}
void berryClearAll() { seedsClear(); berries.clear(); pastPoints.clear(); popups.clear(); berryCollectIndex = 0; berryCollectResetTimer = 0; }

// sessionGoldenDeath: Session.GrabbedGolden is volatile (LevelExit -> Session.Restart drops it); the
// death spot of an un-collected carried golden is memorized in the profile instead, so the next run
// respawns it there (goldenRespawn / goldX,goldY).
static void sessionGoldenDeath() {
	for (const FBerry &b : berries)
		if (b.following && b.golden) {
			AreaSave &a = areaSave();
			a.goldDied = 1; a.goldId = b.id; a.goldRoom = (uint8_t)curRoom;
			a.goldX = (int16_t)(int)b.x; a.goldY = (int16_t)(int)b.y;
		}
}

static bool berryIsFirst(const FBerry &b) { // Strawberry.IsFirstStrawberry
	for (const FBerry &o : berries) { if (&o == &b) break; if (o.kind == 0 && o.following && !o.golden) return false; }
	return true;
}
void berryCollect(FBerry &b) { // Strawberry.OnCollect
	if (b.collected) return;
	b.collected = true; b.following = false;
	b.collectIndex = berryCollectIndex++; berryCollectResetTimer = 2.5f;
	addStrawberry(b.id, b.golden); sess.berries.push_back(b.id); sessUpdateLevelStartDashes(); // Strawberry.OnCollect: Session.UpdateLevelStartDashes
	goneEnts.push_back({b.room, b.idx}); // Session.DoNotLoad
	Audio::Play("event:/game/general/strawberry_get", b.x, b.y, "colour", b.moon ? 3.0f : b.ghost ? 1.0f : b.golden ? 2.0f : 0.0f, "count", (float)b.collectIndex); // CollectRoutine: Moon 3, ghost 1, Golden 2
	// sprite.Play("collect") happens in berrySpriteTick; the berry turns into StrawberryPoints when that animation ends (leaderUpdate)
	saveDirtyMark(); // debounced: flushes through saveTickTelemetry, or at the next key event
	game_log(b.golden ? "golden strawberry collected (%d)" : "strawberry collected (%d)", prof.totalBerries);
}
int berrySlotKey(const FBerry &b) { return (int)(0x40000000u | b.id); } // the carried berry's sprite slot (room entities use 1000 + ents index)
static void berryWiggle(FBerry &b) { // Wiggler.Create(0.4, 4): Value = cos(sine) * Counter
	if (b.wigCounter <= 0.f) return;
	b.wigSine += (float)M_PI * 2.f * 4.f * DT; b.wigCounter = fmaxf(b.wigCounter - DT / 0.4f, 0.f);
}
float berryScale(const FBerry &b) { return b.wigCounter > 0.f ? 1.f + cosf(b.wigSine) * b.wigCounter * 0.35f : 1.f; }

// ---- StrawberryPoints
static void popupAdd(float x, float y, bool ghost, int index, bool moon) { // constructor + Added
	Popup p; p.x = x; p.y = y; p.ghost = ghost; p.moon = moon; p.index = std::min(5, index);
	p.spr.create("strawberry");
	if (moon) p.spr.play("fade_wow"); else { char a[8]; snprintf(a, sizeof a, "fade%d", p.index); p.spr.play(a); }
	for (size_t i = 0; i < popups.size();) { // other StrawberryPoints within 16 px are removed
		float dx = popups[i].x - x, dy = popups[i].y - y;
		if (dx * dx + dy * dy <= 256.f) popups.erase(popups.begin() + (long)i); else i++;
	}
	displacementAddBurst(x, y, 0.3f, 16.f, 24.f, 0.3f); // Displacement.AddBurst(Position, 0.3, 16, 24, 0.3)
	popups.push_back(std::move(p));
}
void popupsUpdate() { // StrawberryPoints.Update (not while the level is frozen; the burst kill of that branch is not ported)
	for (size_t i = 0; i < popups.size();) {
		Popup &p = popups[i];
		p.spr.update();
		bool done = p.spr.finished; // OnFinish: RemoveSelf (the rest of this Update still runs)
		p.y -= 8.f * DT;
		p.x = fminf(fmaxf(p.x, camX + 8.f), camX + 320.f - 8.f); p.y = fminf(fmaxf(p.y, camY + 8.f), camY + 180.f - 8.f);
		p.lightA = approach(p.lightA, 0.f, DT * 4.f);
		const PType &t = p.moon && !p.ghost ? PT_Strawberry_P_MoonGlow : p.ghost ? PT_Strawberry_P_GhostGlow : PT_Strawberry_P_Glow;
		if (sceneOnInterval(0.05f)) p.colorState = p.colorState == 2 ? 1 : 2; // sprite.Color == Color2 ? Color : Color2
		if (sceneOnInterval(0.06f) && p.spr.frame > 11) pEmitN(PS_FG, t, 1, p.x, p.y - 2.f, 8.f, 4.f);
		if (done) popups.erase(popups.begin() + (long)i); else i++;
	}
}
static uint32_t pcToRgba(PColor c) { auto b = [](float v) { return (uint32_t)(fminf(fmaxf(v, 0.f), 1.f) * 255.f + 0.5f); }; return b(c.r) << 24 | b(c.g) << 16 | b(c.b) << 8 | b(c.a); }
void popupsRender(float cx, float cy) {
	for (Popup &p : popups) {
		const PType &t = p.moon && !p.ghost ? PT_Strawberry_P_MoonGlow : p.ghost ? PT_Strawberry_P_GhostGlow : PT_Strawberry_P_Glow;
		p.spr.render(p.x, p.y, cx, cy, p.colorState == 0 ? 0u : pcToRgba(p.colorState == 1 ? t.color : t.color2));
		lightingAdd(p.x, p.y, 0xFFFFFFFFu, p.lightA, 16.f, 24.f); bloomAdd(p.x, p.y, p.lightA, 12.f);
	}
}

static float curveAt(float a, float c, float b, float t) { float u = 1 - t; return u * u * a + 2 * u * t * c + t * t * b; } // SimpleCurve (quadratic)

void leaderUpdate() { // Leader.Update + Follower.Update + Strawberry.Update for the carried berries
	const Player &p = player;
	if (berryCollectResetTimer > 0 && (berryCollectResetTimer -= DT) <= 0) berryCollectIndex = 0; // Player.Update: StrawberryCollectResetTimer
	leaderTime += DT;
	sessGoldTrigger = sess.completed; // Strawberry.Update: player.CollideCheck<GoldBerryCollectTrigger>() || Level.Completed grace
	for (const Ent &e : ents) // the trigger's actual collider box
		if (e.type == E_GOLDBERRYTRIG && !e.removed &&
		    overlap(p.left(), p.top(), p.right(), p.bottom(), e.x, e.y, e.x + e.w, e.y + e.h)) { sessGoldTrigger = true; break; }
	bool hasLeader = !p.dead;
	if (hasLeader && (int)((leaderTime - DT) / 0.02f) != (int)(leaderTime / 0.02f)) {
		pastPoints.insert(pastPoints.begin(), {(float)p.x + p.remX, (float)p.y + p.remY - 8.0f}); // Leader Position (0,-8)
		if (pastPoints.size() > 350) pastPoints.pop_back();
	}
	int num = 5;
	for (FBerry &b : berries) {
		if (b.collected || !b.following) continue;
		if (b.delay > 0) b.delay -= DT;
		if (num < (int)pastPoints.size()) {
			if (b.delay <= 0 && !(b.kind == 2 && b.seedIdx < (int)heldKeys.size() && heldKeys[(size_t)b.seedIdx].turning)) { float k = 1 - powf(0.01f, DT); b.x += (pastPoints[num].first - b.x) * k; b.y += (pastPoints[num].second - b.y) * k; } // Follower.MoveTowardsLeader = false while the key turns
		}
		num += 5;
	}
	for (size_t i = 0; i < berries.size(); i++) {
		FBerry &b = berries[i];
		if (b.kind) continue; // seeds are driven by seeds.cpp
		if (b.burstT > 0.f && (b.burstT -= DT) <= 0.f) { pEmitN(PS_MID, PT_Strawberry_P_WingsBurst, 8, b.x + 8.f, b.y, 4.f, 2.f); pEmitN(PS_MID, PT_Strawberry_P_WingsBurst, 8, b.x - 8.f, b.y, 4.f, 2.f); }
		berryWiggle(b);
		if (b.collected) { // CollectRoutine: while (sprite.Animating) yield; Scene.Add(new StrawberryPoints(...)); RemoveSelf()
			if (berrySpriteTick(b)) { int key = berrySlotKey(b); popupAdd(b.x, b.y, b.ghost, b.collectIndex, b.moon); berries.erase(berries.begin() + i); berrySlots.erase(key); i--; }
			continue;
		}
		if (b.detaching) { // DetatchFollower: SimpleCurve(position, Target, mid + (0, -64)) eased with CubeInOut, Active = false meanwhile
			b.dtT += DT; float t = fminf(b.dtT / b.dtDur, 1.f), e = t <= 0.5f ? t * 2.f * t * 2.f * t * 2.f / 2.f : (1.f - (1.f - (t * 2.f - 1.f)) * (1.f - (t * 2.f - 1.f)) * (1.f - (t * 2.f - 1.f))) / 2.f + 0.5f;
			float mx = b.dtFx + (b.dtTx - b.dtFx) * 0.5f, my = b.dtFy + (b.dtTy - b.dtFy) * 0.5f - 64.f;
			b.x = curveAt(b.dtFx, mx, b.dtTx, e); b.y = curveAt(b.dtFy, my, b.dtTy, e);
			if (t >= 1.f) { b.detaching = false; b.detached = true; }
			continue;
		}
		if (b.detached) { // waiting at the Target: Strawberry.OnPlayer gives it a new Leader
			b.wobble += DT * 4.0f;
			if (!p.dead && overlap(p.left(), p.top(), p.right(), p.bottom(), (int)b.x - 7, (int)b.y - 7, (int)b.x + 7, (int)b.y + 7)) {
				b.detached = false; b.following = true; b.delay = 0.3f; b.wigCounter = 1.f; b.wigSine = 0.f; // wiggler.Start()
				Audio::Play(b.ghost ? "event:/game/general/strawberry_blue_touch" : "event:/game/general/strawberry_touch", b.x, b.y);
			}
			continue;
		}
		if (b.returning) {
			if (b.retDelay > 0) { b.retDelay -= DT; if (b.retDelay > 0) continue; b.retT = 0; }
			b.retT += DT; float t = fminf(b.retT / b.retDur, 1.f), e = sinf(t * 1.5707963f); // Ease.SineOut
			b.x = curveAt(b.fx0, b.cx, b.sx, e); b.y = curveAt(b.fy0, b.cy, b.sy, e);
			if (t >= 1) { berries.erase(berries.begin() + i); i--; }
			continue;
		}
		if (!b.winged) b.wobble += DT * 4.0f;
		else {
			b.y += b.flapSpeed * DT;
			if (b.flyingAway) { if (b.y < map.rooms[b.room].top() - 16) { berries.erase(berries.begin() + i); i--; continue; } }
			else {
				b.flapSpeed = approach(b.flapSpeed, 20.f, 170.f * DT);
				if (b.y < b.sy - 5) b.y = b.sy - 5; else if (b.y > b.sy + 5) b.y = b.sy + 5;
			}
		}
		if (!b.following) continue;
		if (sceneOnInterval(0.08f)) pEmit(PS_FG, b.ghost ? PT_Strawberry_P_GhostGlow : b.golden ? PT_Strawberry_P_GoldGlow : b.moon ? PT_Strawberry_P_MoonGlow : PT_Strawberry_P_Glow, b.x + prRange(-6.f, 6.f), b.y + prRange(-6.f, 6.f)); // Update: the glow while it has a leader
		bool first = berryIsFirst(b);
		if (b.delay <= 0 && first) {
			bool flag = false;
			if (!p.dead && !berriesBlocked()) { // Player.StrawberriesBlocked = CollideCheck<BlockField>() gates every collect branch

				if (b.golden) flag = sessGoldTrigger;
				else if (berrySafeGround()) flag = true;
			}
			if (flag) { b.collectTimer += DT; if (b.collectTimer > 0.15f) { berryCollect(b); continue; } }
			else b.collectTimer = fminf(b.collectTimer, 0.f);
		} else if (followerIndex(b) > 0) b.collectTimer = -0.15f;
	}
}

void berryOnDash() { // Strawberry.OnDash: winged berries fly away
	for (FBerry &b : berries) if (b.winged && !b.flyingAway && !b.collected && !b.returning) { b.flyingAway = true; b.flapSpeed = -200; b.following = false; b.burstT = 0.3f; Audio::PlayDelayed("event:/game/general/strawberry_laugh", 0.1f, b.x, b.y); Audio::PlayDelayed("event:/game/general/strawberry_flyaway", 0.3f, b.x, b.y); } // FlyAwayRoutine: laugh after 0.1 s, flyaway after 0.2 s more (no leader)
}

 // seeds.cpp
void berryPlayerCollider(Ent &e, int hl, int ht, int hr, int hb) { // Strawberry.OnPlayer
	if (e.removed || berryIsFollowing(e.roomIdx, e.entIdx) || seedWaiting(e)) return;
	if (!overlap(hl, ht, hr, hb, e.x - 7, e.y - 7, e.x + 7, e.y + 7)) return;
	FBerry b = {};
	b.room = e.roomIdx; b.idx = e.entIdx; b.id = (uint32_t)(e.roomIdx << 16 | e.entIdx);
	b.x = b.sx = (float)e.x; b.y = b.sy = (float)e.y; b.delay = 0.3f; b.following = true;
	b.winged = (e.d.flags & 1) != 0; b.golden = e.type == E_GOLDBERRY; b.ghost = checkStrawberry(b.id); b.moon = e.type == E_BERRY && (e.d.flags & 2) != 0;
	b.wigCounter = 1.f; b.wigSine = 0.f; // wiggler.Start()
	berries.push_back(b);
	e.removed = true; // the room entity is hidden while the follower carries it
	game_log("strawberry grabbed");
	Audio::Play(b.ghost ? "event:/game/general/strawberry_blue_touch" : "event:/game/general/strawberry_touch", b.x, b.y); // Strawberry.OnPlayer
}
// The player can lose the berry through a room reload; the room entity then reappears at its start (loadRoomEntities).
 // chapterselect.cpp
void berryOnRoomLoad(Ent &e) {
	if (e.type == E_GOLDBERRY) { // Level.LoadLevel "goldenBerry": (CheatMode || ((UnlockedModes >= 3 || DebugMode) && the mode Completed)) && (FurthestSeenLevel == Session.Level || Session.Deaths == 0)
		bool cheat = prof.meta.cheatMode != 0, flag4 = sess.furthest == map.rooms[curRoom].name || sess.deaths == 0, flag5 = unlockedModes() >= 3, completed = areaSave().completed != 0;
		if (!((cheat || (flag5 && completed)) && flag4)) { e.removed = true; e.collidable = false; return; }
	}
	if ((e.type == E_BERRY || e.type == E_GOLDBERRY) && berryIsFollowing(e.roomIdx, e.entIdx)) { e.removed = true; return; }
	if (e.type == E_GOLDBERRY && goldRespawnFromSave) { // goldenRespawn (ASE rule): the golden that died mid-run
		AreaSave &a = areaSave();                        // respawns at its memorized death spot on the next run(s)
		uint32_t id = (uint32_t)(e.roomIdx << 16 | e.entIdx);
		if (a.goldDied && id == a.goldId) e.x = (int)a.goldX, e.y = (int)a.goldY; // inert unless this session booted from a save file
	}
}
