// resume.cpp - SaveData.CurrentSession: the running chapter's Session persisted with the save, "Continue" in the file select (OuiFileSelectSlot.OnContinueSelected ->
// LevelEnter.Go(session, fromSaveData: true)) and the pause menu's Save & Quit (Level.Pause: Session.InArea = true, Session.Deaths++, DeathsInCurrentLevel++, AddDeath, LevelExit(SaveAndQuit)).
// The Session of the decompile is XML serialized inside the save file and is rewritten by every UserIO save while a chapter runs, so a HOME / power loss resumes too; the port keeps it in a
// second file per slot (slot 20 + FileSlot, FNV checked, written by profileSave while a chapter is running) so the profile format stays untouched. Cleared when the chapter completes, on
// "Return to Map" (Session.InArea = false) and with the slot's deletion.
// Stored: area / level / respawn point, time, deaths (+ in level), Cassette / HeartGem / Dreaming / GrabbedGolden / StartedFromBeginning / FirstLevel, StartCheckpoint, CoreMode, Flags, LevelFlags,
// Counters, DoNotLoad, Strawberries, Inventory (Session.Inventory: Dashes / DreamDash / Backpack / NoRefills; format 2, the Old Site mirror sets DreamDash mid-chapter and a Continue lost it),
// format 3: Keys (the held, unused keys), Audio (Music / Ambience events + parameters), ColorGrade, LightingAlphaAdd, BloomBaseAdd, DarkRoomAlpha, Dashes, DashesAtLevelStart, HitCheckpoint.
// format 4: FirstLevel (real state now), UnlockedCSide, BeatBestTime, FurthestSeenLevel, SummitGems (Session's, this run), OldStats (the chapter's three sides as they were when it was entered). Not stored: Session.Keys (a held key reappears in its room, not on the player), a berry following the player, Audio / ColorGrade / Bloom / Lighting state,
// Dashes (the port has no Session.Dashes), OldStats (the chapter panel after quitting shows the saved profile).
#include "game_internal.h"
ResumeSnap pendingResume; bool hasPendingResume = false; bool resumeChapterRunning = false;
static void resWriteStr(std::vector<uint8_t> &b, const std::string &s) { uint32_t n = (uint32_t)s.size(); b.insert(b.end(), (uint8_t *)&n, (uint8_t *)&n + 4); b.insert(b.end(), s.begin(), s.end()); }
static void resWriteU32(std::vector<uint8_t> &b, uint32_t v) { b.insert(b.end(), (uint8_t *)&v, (uint8_t *)&v + 4); }
static bool resReadU32(const std::vector<uint8_t> &b, size_t &p, uint32_t &v) { if (p + 4 > b.size()) return false; memcpy(&v, &b[p], 4); p += 4; return true; }
static bool resReadStr(const std::vector<uint8_t> &b, size_t &p, std::string &s) { uint32_t n; if (!resReadU32(b, p, n) || p + n > b.size() || n > 4096) return false; s.assign((const char *)&b[p], n); p += n; return true; }
static void resumeCapture(ResumeSnap &s) {
	s.mapIdx = mapIndex; s.level = map.rooms[curRoom].name; s.respawnX = respawnX; s.respawnY = respawnY; s.time = sess.time; s.deaths = sess.deaths; s.deathsInLevel = deathsInLevel;
	s.cassette = sess.cassette; s.heart = sess.heart; s.dreaming = sessDreaming; s.grabbedGolden = sess.grabbedGolden; s.startedFromBeginning = sessStartedFromBeginning; s.coreMode = sessCoreMode;
	s.startCheckpoint = startCheckpoint; s.flags = sessFlags; s.levelFlags = lvlVisited; for (auto &c : sessCounters) s.counters[c.first] = c.second;
	s.gone = goneEnts; s.berries = sess.berries; s.firstLevel = sess.firstLevel;
	s.hasV4 = true; s.unlockedCSide = sess.unlockedCSide; s.beatBest = sess.beatBestTime; s.furthest = sess.furthest; s.summitGems = sess.summitGems; s.old = sess.oldStats;
	s.hasV3 = true; s.keys.clear(); for (const HeldKey &k : heldKeys) if (!k.used && !k.turning) s.keys.push_back({k.room, k.idx}); // Session.Keys (Key.RegisterUsed removes a used key)
	s.hasAudio = sessAudioSet; s.audio = sessAudio; s.colorGrade = sessColorGrade; s.lightAdd = lightAdd; s.bloomAdd = sessBloomAddGet(); s.darkAlpha = darkRoomAlpha;
	s.dashes = sess.dashes; s.dashesStart = sess.dashesAtLevelStart; s.hitCheckpoint = sess.hitCheckpoint;
	s.hasInv = true; s.invDashesV = invDashes; s.invDreamV = invDreamDash; s.invBackpackV = invBackpack; s.invNoRefillsV = noRefills; // Session.Inventory
}
static void resumeSerialize(const ResumeSnap &s, std::vector<uint8_t> &b) {
	b.clear(); b.push_back('C'); b.push_back('R'); b.push_back('E'); b.push_back('S'); resWriteU32(b, 4);
	resWriteU32(b, (uint32_t)s.mapIdx); resWriteU32(b, (uint32_t)s.respawnX); resWriteU32(b, (uint32_t)s.respawnY); resWriteU32(b, (uint32_t)s.deaths); resWriteU32(b, (uint32_t)s.deathsInLevel); resWriteU32(b, (uint32_t)s.coreMode);
	resWriteU32(b, (uint32_t)(s.time & 0xFFFFFFFFu)); resWriteU32(b, (uint32_t)(s.time >> 32));
	resWriteU32(b, (s.cassette ? 1u : 0u) | (s.heart ? 2u : 0u) | (s.dreaming ? 4u : 0u) | (s.grabbedGolden ? 8u : 0u) | (s.startedFromBeginning ? 16u : 0u) | (s.firstLevel ? 32u : 0u));
	resWriteStr(b, s.level); resWriteStr(b, s.startCheckpoint);
	resWriteU32(b, (uint32_t)s.flags.size()); for (auto &f : s.flags) resWriteStr(b, f);
	resWriteU32(b, (uint32_t)s.levelFlags.size()); for (auto &f : s.levelFlags) resWriteStr(b, f);
	resWriteU32(b, (uint32_t)s.counters.size()); for (auto &c : s.counters) { resWriteStr(b, c.first); resWriteU32(b, (uint32_t)c.second); }
	resWriteU32(b, (uint32_t)s.gone.size()); for (auto &g : s.gone) { resWriteU32(b, (uint32_t)g.first); resWriteU32(b, (uint32_t)g.second); }
	resWriteU32(b, (uint32_t)s.berries.size()); for (uint32_t v : s.berries) resWriteU32(b, v);
	resWriteU32(b, (uint32_t)s.invDashesV); resWriteU32(b, (s.invDreamV ? 1u : 0u) | (s.invBackpackV ? 2u : 0u) | (s.invNoRefillsV ? 4u : 0u)); // format 2: PlayerInventory
	{ // format 3
		auto wf = [&](float f) { uint32_t u; memcpy(&u, &f, 4); resWriteU32(b, u); };
		auto wtrack = [&](const AudioTrackState &t) { resWriteStr(b, t.Event); resWriteU32(b, (uint32_t)t.Parameters.size()); for (auto &p : t.Parameters) { resWriteStr(b, p.first); wf(p.second); } };
		resWriteU32(b, (uint32_t)s.keys.size()); for (auto &k : s.keys) { resWriteU32(b, (uint32_t)k.first); resWriteU32(b, (uint32_t)k.second); }
		resWriteU32(b, s.hasAudio ? 1u : 0u); wtrack(s.audio.Music); wtrack(s.audio.Ambience);
		resWriteStr(b, s.colorGrade); wf(s.lightAdd); wf(s.bloomAdd); wf(s.darkAlpha);
		resWriteU32(b, (uint32_t)s.dashes); resWriteU32(b, (uint32_t)s.dashesStart); resWriteU32(b, s.hitCheckpoint ? 1u : 0u);
	}
	{ // format 4
		resWriteU32(b, (s.unlockedCSide ? 1u : 0u) | (s.beatBest ? 2u : 0u) | (s.old.valid ? 4u : 0u)); resWriteStr(b, s.furthest); resWriteU32(b, s.summitGems);
		if (s.old.valid) {
			resWriteU32(b, (uint32_t)sizeof(AreaSave)); resWriteU32(b, (uint32_t)sizeof(AreaExtra));
			for (int m = 0; m < 3; m++) {
				resWriteU32(b, (uint32_t)s.old.map[m]); b.insert(b.end(), (const uint8_t *)&s.old.a[m], (const uint8_t *)&s.old.a[m] + sizeof(AreaSave));
				b.insert(b.end(), (const uint8_t *)&s.old.x[m], (const uint8_t *)&s.old.x[m] + sizeof(AreaExtra)); resWriteU32(b, s.old.bestDashes[m]);
			}
		}
	}
	resWriteU32(b, profCrc(b.data(), b.size()));
}
static bool resumeParse(const std::vector<uint8_t> &b, ResumeSnap &s) {
	if (b.size() < 12 || memcmp(b.data(), "CRES", 4)) return false;
	uint32_t crc; memcpy(&crc, &b[b.size() - 4], 4); if (crc != profCrc(b.data(), b.size() - 4)) return false;
	size_t p = 4; uint32_t v, ver; if (!resReadU32(b, p, ver) || (ver < 1 || ver > 4)) return false; // formats 1 (no Inventory), 2 (no format-3 block) and 3 (no format-4 block) are still read
	uint32_t a[6], lo, hi, fl; for (int i = 0; i < 6; i++) if (!resReadU32(b, p, a[i])) return false;
	if (!resReadU32(b, p, lo) || !resReadU32(b, p, hi) || !resReadU32(b, p, fl)) return false;
	s.mapIdx = (int)a[0]; s.respawnX = (int)a[1]; s.respawnY = (int)a[2]; s.deaths = (int)a[3]; s.deathsInLevel = (int)a[4]; s.coreMode = (int)a[5]; s.time = (uint64_t)lo | ((uint64_t)hi << 32);
	s.cassette = fl & 1; s.heart = fl & 2; s.dreaming = fl & 4; s.grabbedGolden = fl & 8; s.startedFromBeginning = fl & 16; s.firstLevel = fl & 32;
	if (!resReadStr(b, p, s.level) || !resReadStr(b, p, s.startCheckpoint)) return false;
	uint32_t n; std::string str;
	if (!resReadU32(b, p, n) || n > 4096) return false; for (uint32_t i = 0; i < n; i++) { if (!resReadStr(b, p, str)) return false; s.flags.insert(str); }
	if (!resReadU32(b, p, n) || n > 4096) return false; for (uint32_t i = 0; i < n; i++) { if (!resReadStr(b, p, str)) return false; s.levelFlags.insert(str); }
	if (!resReadU32(b, p, n) || n > 4096) return false; for (uint32_t i = 0; i < n; i++) { if (!resReadStr(b, p, str) || !resReadU32(b, p, v)) return false; s.counters[str] = (int)v; }
	if (!resReadU32(b, p, n) || n > 65536) return false; for (uint32_t i = 0; i < n; i++) { uint32_t r, e; if (!resReadU32(b, p, r) || !resReadU32(b, p, e)) return false; s.gone.push_back({(int)r, (int)e}); }
	if (!resReadU32(b, p, n) || n > 4096) return false; for (uint32_t i = 0; i < n; i++) { if (!resReadU32(b, p, v)) return false; s.berries.push_back(v); }
	if (ver >= 2) { uint32_t d, f; if (!resReadU32(b, p, d) || !resReadU32(b, p, f) || d > 2) return false; s.hasInv = true; s.invDashesV = (int)d; s.invDreamV = f & 1; s.invBackpackV = f & 2; s.invNoRefillsV = f & 4; }
	if (ver >= 3) {
		auto rf = [&](float &f) { uint32_t u; if (!resReadU32(b, p, u)) return false; memcpy(&f, &u, 4); return true; };
		auto rtrack = [&](AudioTrackState &t) { uint32_t c; if (!resReadStr(b, p, t.Event) || !resReadU32(b, p, c) || c > 64) return false; t.Parameters.clear(); for (uint32_t i = 0; i < c; i++) { std::string k; float f; if (!resReadStr(b, p, k) || !rf(f)) return false; t.Parameters.push_back({k, f}); } return true; };
		uint32_t nk, ha, hc;
		if (!resReadU32(b, p, nk) || nk > 64) return false;
		for (uint32_t i = 0; i < nk; i++) { uint32_t r, e; if (!resReadU32(b, p, r) || !resReadU32(b, p, e)) return false; s.keys.push_back({(int)r, (int)e}); }
		if (!resReadU32(b, p, ha) || !rtrack(s.audio.Music) || !rtrack(s.audio.Ambience)) return false; s.hasAudio = ha != 0;
		if (!resReadStr(b, p, s.colorGrade) || !rf(s.lightAdd) || !rf(s.bloomAdd) || !rf(s.darkAlpha)) return false;
		uint32_t d0, d1; if (!resReadU32(b, p, d0) || !resReadU32(b, p, d1) || !resReadU32(b, p, hc)) return false;
		s.dashes = (int)d0; s.dashesStart = (int)d1; s.hitCheckpoint = hc != 0; s.hasV3 = true;
	}
	if (ver >= 4) {
		uint32_t f, sg; if (!resReadU32(b, p, f) || !resReadStr(b, p, s.furthest) || !resReadU32(b, p, sg)) return false;
		s.unlockedCSide = f & 1; s.beatBest = f & 2; s.summitGems = (uint8_t)sg; s.hasV4 = true;
		if (f & 4) {
			uint32_t sa, sx; if (!resReadU32(b, p, sa) || !resReadU32(b, p, sx)) return false;
			if (sa != sizeof(AreaSave) || sx != sizeof(AreaExtra)) return false; // another layout: the file is not trusted
			for (int m = 0; m < 3; m++) {
				uint32_t mp, bd; if (!resReadU32(b, p, mp) || p + sa + sx > b.size()) return false;
				s.old.map[m] = (int)mp; memcpy(&s.old.a[m], &b[p], sa); p += sa; memcpy(&s.old.x[m], &b[p], sx); p += sx;
				if (!resReadU32(b, p, bd)) return false; s.old.bestDashes[m] = (uint16_t)bd;
			}
			s.old.valid = true;
		}
	}
	return s.mapIdx >= 0 && s.mapIdx < 26;
}
bool resumeRead(int slot, ResumeSnap &s) {
	size_t n = 0; uint8_t *d = plat_save_read(RES_SLOT_BASE + slot, &n); if (!d) return false;
	std::vector<uint8_t> b(d, d + n); free(d);
	ResumeSnap t; if (!resumeParse(b, t)) return false;
	s = std::move(t); return true;
}
void resumeClear() { resumeChapterRunning = false; if (profLoaded && !tas.active && !profBad(profSlot)) plat_save_write(RES_SLOT_BASE + profSlot, nullptr, 0); } // CurrentSession = null / InArea = false
void oldStatsCapture(int mapIdx) { // Session.OldStats: the stats of the chapter's three sides when it was entered
	OldStatsSnap &o = sess.oldStats; o = OldStatsSnap(); int c = chapterOfMap(mapIdx);
	for (int m = 0; m < 3; m++) { int mi = chapters[c].side[m]; o.map[m] = mi; if (mi < 0 || mi >= PROF_AREAS) continue; o.a[m] = prof.area[mi]; o.x[m] = prof.extra[mi]; o.bestDashes[m] = prof.totals.bestDashes[mi]; }
	o.valid = true;
}
void resumeWrite() { // every save while a chapter runs also stores the Session
	if (!resumeChapterRunning || !profLoaded || tas.active || uiMode != UI_PLAY || sess.completed || map.rooms.empty() || profBad(profSlot)) return;
	ResumeSnap s; resumeCapture(s); std::vector<uint8_t> b; resumeSerialize(s, b); saveWrite(RES_SLOT_BASE + profSlot, b.data(), b.size());
}
void resumeApplyPending() { // Session deserialized: called by startMap after game_reset cleared the session state
	if (!hasPendingResume) return;
	const ResumeSnap &s = pendingResume; hasPendingResume = false;
	sessFlags = s.flags; lvlVisited = s.levelFlags; sessCounters.clear(); for (auto &c : s.counters) sessCounters[c.first] = c.second;
	goneEnts = s.gone; sess.berries = s.berries; sess.time = s.time; sess.deaths = s.deaths; deathsInLevel = s.deathsInLevel;
	sess.cassette = s.cassette; sess.heart = s.heart; sess.grabbedGolden = s.grabbedGolden; sessDreaming = s.dreaming; sessStartedFromBeginning = s.startedFromBeginning;
	coreMode = sessCoreMode = s.coreMode;
	sess.firstLevel = s.firstLevel;
	if (s.hasV4) { sess.unlockedCSide = s.unlockedCSide; sess.beatBestTime = s.beatBest; sess.furthest = s.furthest; sess.summitGems = s.summitGems; if (s.old.valid) sess.oldStats = s.old; }
	if (s.hasV3) { // Session.Keys / Audio / ColorGrade / LightingAlphaAdd / BloomBaseAdd / DarkRoomAlpha / Dashes / DashesAtLevelStart / HitCheckpoint
		heldKeys.clear(); for (auto &k : s.keys) { HeldKey hk; hk.room = k.first; hk.idx = k.second; heldKeys.push_back(hk); } // Level.LoadLevel: new Key(player, id) for every id (keysRespawn spawns the followers)
		if (s.hasAudio) { sessAudio = s.audio; sessAudioSet = true; }
		sessColorGrade = s.colorGrade; lightAdd = s.lightAdd; sessBloomAddSet(s.bloomAdd); darkRoomAlpha = s.darkAlpha;
		sess.dashes = s.dashes; sess.dashesAtLevelStart = s.dashesStart; sess.hitCheckpoint = s.hitCheckpoint;
	}
	if (s.hasInv) { invDashes = s.invDashesV; invDreamDash = s.invDreamV; invBackpack = s.invBackpackV; noRefills = s.invNoRefillsV; } // Session.Inventory is part of the deserialized Session
}
void resumeSaveAndQuit() { // Level.Pause "Save & Quit"
	sess.deaths++; deathsInLevel++; prof.totalDeaths++; areaSave().deaths++; statsIncrement(STAT_DEATHS); // Session.Deaths++, DeathsInCurrentLevel++, SaveData.AddDeath
	resumeChapterRunning = true; profileSave(); resumeWrite(); // the save carries CurrentSession (InArea = true)
	resumeChapterRunning = false;
	overworldBegin(5 /* SM_MAINMENU */); // LevelExit(SaveAndQuit): OverworldLoader(StartMode.MainMenu)
}
