// profile.h - declarations from core/profile.cpp that other modules use.
#pragma once

void saveDirtyMark();
void saveTickTelemetry();
void saveFlush();
enum { PROF_AREAS = 40, PROF_BERRIES = 48, PROF_SLOTS = 3, PROF_GOLDENS = 8, PROF_VERSION = 2, PROF_POEMS = 16, PROF_CKPTS = 8 };
struct AreaSave { // AreaModeStats + the goldenberry ledger (one entry per map index)
	uint32_t deaths = 0, bestDeaths = 0;
	uint64_t time = 0, bestTime = 0;           // 100ns ticks
	uint8_t heart = 0, cassette = 0, completed = 0, pad = 0;
	uint16_t nBerries = 0, pad2 = 0;
	uint32_t berries[PROF_BERRIES] = {};       // collected strawberry ids: room << 16 | entity index
	// goldenberry ledger: everything below is save version 2 (an old file is rejected by the
	// version/CRC check on load and falls back to defaults - parsing never crashes)
	uint32_t goldens[PROF_GOLDENS] = {};       // collected golden ids (a chapter usually has one)
	uint32_t goldId = 0;                       // golden that died un-collected ...
	int16_t goldX = 0, goldY = 0;              // ... its death position is memorized (goldenRespawn)
	uint16_t nGolden = 0; uint8_t goldRoom = 0, goldDied = 0, pad3[3] = {};
};
struct AreaExtra { // AreaModeStats: FullClear, BestFullClearTime, SingleRunCompleted
	uint64_t bestFullClearTime = 0;            // 100ns ticks
	uint8_t fullClear = 0, singleRunCompleted = 0, pad[6] = {};
};
struct SaveTotals { // SaveData.TotalJumps / TotalWallJumps / TotalDashes, AreaModeStats.BestDashes (per map index), RevealedChapter9 (appended before the crc: a file saved before it loads with zeros)
	uint32_t jumps = 0, wallJumps = 0, dashes = 0; uint16_t bestDashes[PROF_AREAS] = {}; uint8_t revealed9 = 0, pad[3] = {};
};
struct SaveMeta { // SaveData.LastSave (DateTime ticks), CheatMode, TheoSisterName, Version (appended before the crc: a file saved before it loads zeroed, then AfterInitialize fills the names)
	uint64_t lastSave = 0; uint8_t cheatMode = 0, pad[7] = {}; char theoSister[16] = {}; char version[16] = {};
};
struct Profile { // SaveData
	char magic[4] = {'C', 'L', 'S', 'T'}; uint32_t version = PROF_VERSION;
	char name[16] = "MADELINE";
	uint64_t time = 0; uint32_t totalDeaths = 0, totalBerries = 0;
	uint8_t assistMode = 0, variantMode = 0, speedrunClock = 0, pad = 0; // Settings: clock 0 off, 1 chapter, 2 file
	uint8_t mapUnlocked = 0; uint8_t lastArea = 0, lastMode = 0, pad3 = 0; // SaveData.UnlockedAreas: a new file starts with the Prologue only; completing chapter c unlocks c + 1
	AreaSave area[PROF_AREAS];
	uint32_t totalGolden = 0; uint8_t summitGems = 0, pad4[3] = {}; // SaveData.SummitGems[6] as a bitmask (7A summit gems; older files read 0)
	// everything from `extra` on is appended after the original layout: a file saved before it (same prefix, no extra) still loads (profileParse), the extra reads 0
	AreaExtra extra[PROF_AREAS];               // AreaModeStats fields the first layout did not store
	uint8_t poem[PROF_POEMS] = {};             // SaveData.Poem: crystal heart poem ids in journal order (index into poemIds + 1, 0 = end of the list)
	uint32_t sflags = 0;                       // SaveData.Flags as a bitmask over SAVE_FLAGS (cutscenes/npc.cpp): MetTheo, TheoKnowsName, ... (older files read 0)
	uint8_t ckpt[PROF_AREAS][PROF_CKPTS] = {}; // AreaModeStats.Checkpoints in the order they were reached: index into the area's checkpoint table (checkpoints.cpp) + 1, 0 = end (older files read 0)
	Assists assists;                           // SaveData.Assists (assist.cpp): appended before the crc; a file saved before it loads with Assists.Default (profileParse)
	SaveTotals totals;                         // SaveData.TotalJumps / TotalWallJumps / TotalDashes / RevealedChapter9, AreaModeStats.BestDashes: appended before the crc (profileParse)
	SaveMeta meta;                             // SaveData.LastSave / CheatMode / TheoSisterName / Version: appended before the crc (profileParse)
	uint32_t crc = 0;                          // FNV-1a over everything before this word; verified on load
};
static_assert(offsetof(Profile, assists) % 4 == 0, "the pre-assists crc must sit where assists starts");
static_assert(offsetof(Profile, totals) % 4 == 0, "the pre-totals crc must sit where totals starts");
static_assert(offsetof(Profile, meta) % 8 == 0, "SaveMeta holds a 64 bit time");
extern Profile prof;
extern int profSlot;
extern bool profLoaded;
void fileErrorSaveFailed(int slot);
bool saveWrite(int slot, const void *data, size_t size);
enum Stat { STAT_DEATHS, STAT_DASHES, STAT_BERRIES, STAT_GOLDBERRIES, STAT_PICO_DEATHS, STAT_PICO_COMPLETES, STAT_PICO_BERRIES, STAT_COUNT };
extern const char *const statNames[STAT_COUNT];
struct StatsRec { char magic[4] = {'S', 'T', 'A', 'T'}; uint32_t v[STAT_COUNT] = {}; uint32_t crc = 0; };
extern StatsRec statsRec;
extern bool statsLoaded , statsDirty;
static const int STATS_SLOT = 12;
void statsLoad();
void statsIncrement(Stat stat, int increment = 1);
uint32_t statsLocal(Stat stat);
void statsStore();
bool profBad(int slot);
void profBadSet(int slot, bool bad);
void profileReset();
uint32_t profCrc(const uint8_t *d, size_t n);
bool profileParse(const uint8_t *d, size_t n, Profile &out);
std::string dialogClean(const char *key);
void cheatRefresh();
void resumeWrite();
void saveIconShow();
void saveIconUpdate();
void saveIconRender();
void profileSave();
bool profileSlotExists(int slot, Profile *out = nullptr);
void profileDelete(int slot);
AreaSave &areaSave(int mapIdx = -1);
bool checkStrawberry(uint32_t id);
extern const char *const poemIds[PROF_POEMS];
void registerPoemEntryForMap();
struct OldStatsSnap { // Session.OldStats: the chapter's AreaStats (its three sides) cloned when the chapter was entered (OuiChapterPanel.Start -> new Session(area, checkpoint, oldStats))
	bool valid = false; int map[3] = {-1, -1, -1}; AreaSave a[3]; AreaExtra x[3]; uint16_t bestDashes[3] = {};
};
struct SessionStats { // Session: Time, Deaths, Strawberries (this run of the chapter)
	uint64_t time = 0; int deaths = 0; std::vector<uint32_t> berries; bool heart = false, cassette = false, grabbedGolden = false, completed = false;
	int dashes = 0, dashesAtLevelStart = 0; bool hitCheckpoint = false; // Session.Dashes / DashesAtLevelStart / HitCheckpoint
	bool firstLevel = true, unlockedCSide = false, beatBestTime = false; std::string furthest; uint8_t summitGems = 0; OldStatsSnap oldStats; // Session.FirstLevel / UnlockedCSide / BeatBestTime / FurthestSeenLevel / SummitGems[6] (bit mask) / OldStats
};
extern SessionStats sess;
extern bool lvTimerStarted , lvTimerStopped;
static const uint64_t TICKS_PER_FRAME = 166667;
void sessionReset();
void sessionTick();
void fmtTime(uint64_t ticks, char *out, size_t n, bool hours = true);
struct FBerry {
	int room, idx; uint32_t id;
	float x, y, sx, sy;       // position / start
	float delay;               // Follower.DelayTimer
	float collectTimer;        // Strawberry.collectTimer
	float wigCounter, wigSine; // Strawberry.wiggler (0.4 s, 4 Hz): Sprite.Scale = 1 + v * 0.35, started by OnPlayer
	float wobble, flapSpeed, retT, retDur, retDelay, cx, cy, fx0, fy0;
	bool golden, winged, ghost, flyingAway, following, returning, collected; bool moon = false; // moon: Strawberry.Moon (Farewell)
	int collectIndex;
	float burstT;              // Strawberry.OnDash Alarm (Follower.FollowDelay) for the wings burst
	int kind;                  // 0 strawberry, 1 StrawberrySeed (seeds.cpp: shares the Leader's follower order / PastPoints)
	int seedIdx;
	bool detaching, detached, noReturn;   // DetachStrawberryTrigger (playback.cpp): flying to the Target / waiting there, ReturnHomeWhenLost = false
	float dtT, dtDur, dtFx, dtFy, dtTx, dtTy;
};
extern std::vector<FBerry> berries;
extern std::vector<std::pair<float, float>> pastPoints;
extern float hudBerryWait , hudBerryUpdate , hudLerp , hudShown;
extern int hudAmount;
extern float hudFlash , hudWiggle;
struct Popup { // StrawberryPoints (Depth -2000100; Persistent | TransitionUpdate | FrozenUpdate)
	float x, y; int index; bool ghost, moon;
	Sprite spr; int colorState = 0; float lightA = 1.f; // sprite.Color: 0 White, 1 Color, 2 Color2 of the glow particle; VertexLight(White, 1, 16, 24).Alpha (= BloomPoint(1, 12).Alpha)
};
void popupsUpdate();
void popupsRender(float cx, float cy);
float berryScale(const FBerry &b);
int berrySlotKey(const FBerry &b);
extern std::vector<Popup> popups;
void seedOnLose(int i);
void seedsClear();
void berryClearAll();
void berryCollect(FBerry &b);
void leaderUpdate();
bool seedWaiting(const Ent &e);
void berryPlayerCollider(Ent &e, int hl, int ht, int hr, int hb);
int unlockedModes();
void berryOnRoomLoad(Ent &e);
