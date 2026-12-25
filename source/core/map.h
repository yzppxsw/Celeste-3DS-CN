// map.h - declarations from core/map.cpp that other modules use.
#pragma once

struct Decal { int sub; float x, y, sx, sy; int fx = -1; bool hide = false; /* RumbleTrigger hides the crack decals until the quake */ /* decalfx.cpp: index of the decal's behaviour (animation / banner / parallax / core swap), -1 = static image */ };
enum { E_JUMPTHRU = 1, E_ZIPMOVER, E_CRUMBLE, E_REFILL, E_SPRING, E_SPRINGL, E_SPRINGR, E_FALLING, E_DASHBLOCK,
       E_FAKEWALL, E_SPIKEU, E_SPIKED, E_SPIKEL, E_SPIKER, E_BERRY,
       E_SPINNER, E_ROTSPIN, E_TRACKSPIN, E_CLOUD, E_CLUTTER, E_BARRIER, E_KILLBOX, E_EXITBLOCK, E_DREAMBLOCK,
       E_BOOSTER, E_FEATHER, E_BUMPER, E_STARJUMP, E_WATER, E_MIRROR, E_TOUCHSWITCH, E_SWITCHGATE, E_DECALSOLID, E_KEY, E_LOCKBLOCK, E_OSHIRODOOR, E_TALKNPC, E_SINKING, E_CSNPC, E_MOVINGPLAT, E_CLUTTERNPC, E_CLUTTERDOOR, E_CLUTTERSWITCH, E_ANGRYOSHIRO, E_CAMOFFSET, E_WINDTRIGGER, E_WINDPATTERN, E_MOVEBLOCK, E_WINDATTACK, E_SNOWBALL, E_SWAPBLOCK, E_DASHSWITCH, E_TEMPLEGATE, E_DARKROOM, E_CASSETTE, E_CASSITEM, E_PORTAL, E_CURTAIN, E_SEEKER, E_SEEKERBARRIER, E_CRACKED, E_THEO, E_HEART, E_BONFIRE, E_PLATEAU,
       // M2: converted-but-not-yet-ported types (66..160; must mirror convert.py ENT_TYPES). Inert until implemented.
       E_SUMMITBG, E_ALTMUSICTRIG, E_AMBTRIG, E_BADELINEBOOST, E_BIGWATERFALL,
       E_BIRD, E_BIRDGEM, E_BLOCKFIELD, E_BLOOMFADE, E_BOUNCEBLOCK,
       E_BRIDGE, E_BRIDGEFIXED, E_CAMADVTRIG, E_CAMOFFTRIG, E_CAMTARGETTRIG,
       E_RESPAWNTRIG, E_CHECKPOINT, E_CPBLOCKTRIG, E_CLIFFFLAG, E_CLIFFSIDEFLAG,
       E_CLOTHESLINE, E_CABINET, E_COBWEB, E_CONDITIONBLOCK, E_COREMESSAGE,
       E_COREMODETOGGLE, E_COVERUPWALL, E_CREDITSTRIG, E_CRUSHBLOCK, E_DARKCHASER,
       E_DOOR, E_EVENTTRIG, E_FINALBOSS, E_BOSSFALLINGBLOCK, E_BOSSMOVINGBLOCK,
       E_FIREBALL, E_FIREBARRIER, E_FLOATING_DEBRIS, E_FLUTTERBIRD, E_FOREGROUND_DEBRIS,
       E_GOLDBERRY, E_GOLDBERRYTRIG, E_GONDOLA, E_HAHAHA, E_HANGINGLAMP,
       E_HEARTGEMDOOR, E_ICEBLOCK, E_INTERACTTRIG, E_INTROCAR, E_INTROCRUSHER,
       E_LAMP, E_LIGHTFADE, E_LIGHTBEAM, E_LOOKOUTBLOCKER, E_MEMORIAL,
       E_MEMORIALTEXT, E_MINITEXTBOXTRIG, E_MUSICFADETRIG, E_NOREFILLTRIG, E_OSHIROTRIG,
       E_PAYPHONE, E_PICOCONSOLE, E_PLAYERSEEKER, E_HEARTSTATUE, E_LANTERN,
       E_ROOFENDING, E_RESORTMIRROR, E_RESPAWNTARGETTRIG, E_RIDGEGATE, E_RISINGLAVA,
       E_SANDWICHLAVA, E_SEEKERSTATUE, E_SOUNDSOURCE, E_SPAWNTRIG, E_SUMMITGEMMGR,
       E_SUMMITCHECKPOINT, E_SUMMITCLOUD, E_SUMMITGEM, E_BIGEYEBALL, E_TEMPLEEYE,
       E_TEMPLEMIRROR, E_TENTACLES, E_THEOHOLDINGBARRIER, E_THEOPEDESTAL, E_TORCH,
       E_TOWERVIEWER, E_TRAPDOOR, E_TRIGSPIKED, E_TRIGSPIKEL, E_TRIGSPIKER,
       E_TRIGSPIKEU, E_WALLBOOSTER, E_WATERFALL, E_WHITEBLOCK, E_WIRE,
       E_LIGHTNING /* 161: Farewell (lightning.cpp); numbers 161+ mirror convert.py ENT_TYPES */, E_CRUMBLEWALL, E_RUMBLETRIG, /* 162, 163: rumble.cpp */ E_BREAKERBOX, /* 164: breakerbox.cpp */ E_FLOATY, /* 165: floaty.cpp */
       E_BRIDGETILE, E_CARPART, E_PAVEMENT /* runtime-only: spawned by Bridge/IntroCar.Added (cutscenes/ch0_ch2.cpp) */,
       E_EYESHOCK /* runtime-only: TempleBigEyeballShockwave (temple.cpp) */,
       E_HEARTDOORBOT /* runtime-only: HeartGemDoor's BotSolid (heartdoor.cpp) */,
       E_GLIDER = 240 /* 240..252 mirror convert.py ENT_TYPES (map record types are uint8; port/fw-entities) */, E_PUFFER, E_FLINGBIRD, E_FLINGBIRDINTRO, E_BIRDPATH, E_BIRDPATHTRIG, E_MOONCREATURE, E_PBBILLBOARD, E_PBTUTORIAL, E_KEVINSPC, E_WAVEDASHMACHINE, E_POWERNUM, E_DETACHTRIG, E_MOONGLITCH /* 253 */, E_CUTSCENENODE /* 254: CutsceneNode, d.tiles = nodeName */, E_BLACKHOLESTR /* 255: BlackholeStrengthTrigger, d.flags = strength */ };
struct EntData { int type, id, x, y, w, h, nx, ny, flags; std::vector<uint16_t> tiles; };
std::string entString(const EntData &d);
struct Room {
	std::string name; int x, y, w, h;
	std::vector<std::pair<int, int>> spawns;
	std::vector<Decal> bgDecals, fgDecals;
	// LevelData audio attributes (<map>.aud): music/alt_music/ambience handles, music layers 1-4, progress (-1 = unset), whispers, underwater
	struct AudTrig { int type = 0, x = 0, y = 0, w = 0, h = 0; std::string track, parameter, dir, oldTrack; bool reset = true, inside = false; int progress = 0; float fadeA = 0, fadeB = 1, from = 0, to = 0; };
	std::vector<AudTrig> audTrig; // musicTrigger(1) / altMusicTrigger(2) / musicFadeTrigger(3) / ambienceParamTrigger(4)
	std::string audMusic, audAlt, audAmb; bool audLayer[4] = {true, true, true, true}; int audProgress = -1, audAmbProgress = -1; bool audWhisper = false, audDelayAlt = false, audUnderwater = false, disableDown = false, space = false; /* LevelData.DisableDownTransition (<map>.aud column 11), LevelData.Space (column 12) */
	std::vector<EntData> ents;
	int left() const { return x; } int right() const { return x + w; }
	int top() const { return y; } int bottom() const { return y + h; }
};
struct Tile { uint16_t sub; uint8_t tx, ty; };
struct Map {
	std::string name; int TX, TY, W, H;
	std::vector<Tile> tiles;
	int CW = 0, CH = 0; std::vector<int32_t> index; std::vector<uint8_t> chunks; // 16x16 chunks: fg u16[256], bg u16[256], solid u8[256]
	const uint8_t *chunk(int tx, int ty) const {
		if (tx < 0 || ty < 0 || tx >= W || ty >= H) return nullptr;
		int ci = index[(ty >> 4) * CW + (tx >> 4)];
		return ci < 0 ? nullptr : chunks.data() + (size_t)ci * 1280;
	}
	uint16_t layer(int tx, int ty, int bgLayer) const {
		const uint8_t *c = chunk(tx, ty); if (!c) return 0xFFFF;
		uint16_t v; memcpy(&v, c + bgLayer * 512 + ((ty & 15) * 16 + (tx & 15)) * 2, 2); return v;
	}
	bool solid(int tx, int ty) const { const uint8_t *c = chunk(tx, ty); return c && c[1024 + (ty & 15) * 16 + (tx & 15)]; }
	std::vector<Room> rooms;
	// audio: <map>.surf sidecar (tools/convert.py): SurfaceIndex per tile in the chunk layout of `chunks`, and the tile type of tile boxes
	std::vector<uint8_t> surf; struct TileBox { int x, y; char c; }; std::vector<TileBox> tileBoxes;
};
extern const char *mapNames[27];
int mapAreaNumber(int idx);
static const int mapCount = 8;
extern int mapIndex;
extern int deathsInLevel;
extern int invDashes;
extern bool invDreamDash;
extern int startMapIdx;
extern std::string startRoom;
void resumeApplyPending();
extern bool resumeSpawnValid;
extern int resumeSpawnX , resumeSpawnY;
void checkpointSessionApply(int mapIdx);
extern std::string startCheckpoint;
extern Map map;
void clearCrumbleG();
void tileCacheInvalidate();
void tileCacheFree();
extern int curRoom;
bool loadMap(const char *name);
extern int wbBgRoom;
extern bool wbPlayerBehind;
static inline bool solidTile(int tx, int ty) {
	int wx = tx, wy = ty;
	tx -= map.TX; ty -= map.TY;
	if (tx < 0 || ty < 0 || tx >= map.W || ty >= map.H) return false;
	if (map.solid(tx, ty)) return true;
	if (wbBgRoom >= 0 && wbBgRoom < (int)map.rooms.size()) { const Room &r = map.rooms[(size_t)wbBgRoom]; if (wx * 8 >= r.left() && wx * 8 < r.right() && wy * 8 >= r.top() && wy * 8 < r.bottom() && map.layer(tx, ty, 1) != 0xFFFF) return true; } // WhiteBlock.bgSolidTiles: Grid over Bg != '0'
	return false;
}
extern int coreMode;
int surfaceIndexAt(int px, int py);
char tileBoxType(int x, int y, char dflt);
bool tilesRect(int l, int t, int r, int b);
int roomAt(int px, int py);
