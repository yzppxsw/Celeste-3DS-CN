// map.cpp - map data: rooms, tiles, entity records, map loading.
// (Split out of game.cpp; ported from the decompiled Celeste 1.4.0.0 like the rest.)
// ------------------------------------------------------------------ map data
#include "game_internal.h"
 // id = the raw map entity id (ridgeGate's GotCollectables resolves 'room:x' through it)
std::string entString(const EntData &d) { std::string s; for (uint16_t c : d.tiles) s.push_back((char)c); return s; } // key attribute of eventTrigger/minitextboxTrigger/memorial/... (convert.py STR_ATTRS)

const char *mapNames[] = {"0-Intro", "1-ForsakenCity", "2-OldSite", "3-CelestialResort",
                                 "4-GoldenRidge", "5-MirrorTemple", "6-Reflection", "7-Summit", "5H-MirrorTemple", "6H-Reflection",
                                 "1H-ForsakenCity", "2H-OldSite", "3H-CelestialResort", "4H-GoldenRidge", "7H-Summit",
                                 "1X-ForsakenCity", "2X-OldSite", "3X-CelestialResort", "4X-GoldenRidge", "5X-MirrorTemple",
                                 "6X-Reflection", "7X-Summit", "8-Epilogue", "9-Core", "9H-Core", "9X-Core", "LostLevels"};
int mapAreaNumber(int idx) { return mapNames[idx][0] == 'L' ? 10 : mapNames[idx][0] - '0'; } // AreaKey.ID of a map (LostLevels = Farewell = area 10)
 // M key cycles the A-side campaign (indices 0..7); B/C/Epilogue/Core load via CH=
int mapIndex = 1;
int deathsInLevel = 0; // Session.DeathsInCurrentLevel: reset on every room transition (Level.TransitionTo), counted with Session.Deaths
int invDashes = 1;      // PlayerInventory.Dashes for the current chapter
bool invDreamDash = true;
int startMapIdx = 1; std::string startRoom;  bool resumeSpawnValid = false; int resumeSpawnX = 0, resumeSpawnY = 0;  std::string startCheckpoint; // startCheckpoint: Session.StartCheckpoint (checkpoints.cpp)
Map map;
   // drawTiles chunk cache (map tiles are immutable between loadMap calls)
int curRoom = 0;

bool loadMap(const char *name) {
	char fn[64]; snprintf(fn, sizeof fn, "%s.map", name);
	size_t n; uint8_t *d = plat_load(fn, &n);
	if (!d || memcmp(d, "CMP2", 4)) { plat_log("%s missing\n", fn); return false; }
	Map m; m.name = name;
	{
		char sfn[64]; snprintf(sfn, sizeof sfn, "%s.surf", name); size_t sn; uint8_t *sd = plat_load(sfn, &sn);
		if (sd && sn >= 12 && !memcmp(sd, "CSF1", 4)) {
			uint32_t nc; memcpy(&nc, sd + 4, 4);
			if (sn >= 8 + (size_t)nc * 256 + 4) {
				m.surf.assign(sd + 8, sd + 8 + (size_t)nc * 256);
				uint32_t ne; memcpy(&ne, sd + 8 + (size_t)nc * 256, 4); const uint8_t *q = sd + 12 + (size_t)nc * 256;
				for (uint32_t i = 0; i < ne && (size_t)(q - sd) + 9 <= sn; i++, q += 9) { Map::TileBox b; memcpy(&b.x, q, 4); memcpy(&b.y, q + 4, 4); b.c = (char)q[8]; m.tileBoxes.push_back(b); }
			}
		}
		free(sd);
	}
	Reader r(d, n); r.p = 4;
	m.TX = r.get<int32_t>(); m.TY = r.get<int32_t>(); m.W = r.get<int32_t>(); m.H = r.get<int32_t>();
	int nt = r.get<int32_t>(); m.tiles.resize(nt);
	for (auto &t : m.tiles) { t.sub = r.get<uint16_t>(); t.tx = r.get<uint8_t>(); t.ty = r.get<uint8_t>(); }
	m.CW = r.get<int32_t>(); m.CH = r.get<int32_t>(); int nc = r.get<int32_t>();
	m.index.resize((size_t)m.CW * m.CH); memcpy(m.index.data(), d + r.p, m.index.size() * 4); r.p += m.index.size() * 4;
	m.chunks.resize((size_t)nc * 1280); memcpy(m.chunks.data(), d + r.p, m.chunks.size()); r.p += m.chunks.size();
	int nr = r.get<int32_t>(); m.rooms.resize(nr);
	for (auto &rm : m.rooms) {
		rm.name = r.str();
		rm.x = r.get<int32_t>(); rm.y = r.get<int32_t>(); rm.w = r.get<int32_t>(); rm.h = r.get<int32_t>();
		int ns = r.get<int32_t>();
		if (ns > 0) rm.spawns.reserve(ns);
		for (int i = 0; i < ns; i++) { int sx = r.get<int32_t>(); int sy = r.get<int32_t>(); rm.spawns.push_back({sx, sy}); }
		for (int k = 0; k < 2; k++) {
			int nd = r.get<int32_t>();
			if (nd > 0) (k == 0 ? rm.bgDecals : rm.fgDecals).reserve(nd);
			for (int i = 0; i < nd; i++) {
				Decal dc; dc.sub = r.get<uint16_t>(); dc.x = r.get<float>(); dc.y = r.get<float>();
				dc.sx = r.get<float>(); dc.sy = r.get<float>();
				(k == 0 ? rm.bgDecals : rm.fgDecals).push_back(dc);
			}
		}
		int nsp = r.get<int32_t>(); r.p += nsp * 13; // legacy spike list (spikes are entities now)
		int ne = r.get<int32_t>();
		if (ne > 0) rm.ents.reserve(ne);
		for (int i = 0; i < ne; i++) {
			EntData e;
			e.type = r.get<uint8_t>(); e.x = r.get<int32_t>(); e.y = r.get<int32_t>(); e.w = r.get<int32_t>(); e.h = r.get<int32_t>();
			e.nx = r.get<int32_t>(); e.ny = r.get<int32_t>(); e.flags = r.get<uint16_t>();
			int ntl = r.get<uint16_t>(); e.id = r.get<int32_t>();
			if (ntl) e.tiles.reserve(ntl);
			for (int k = 0; k < ntl; k++) e.tiles.push_back(r.get<uint16_t>());
			rm.ents.push_back(std::move(e));
		}
	}
	free(d);
	{
		char afn[64]; snprintf(afn, sizeof afn, "%s.aud", name); size_t an; uint8_t *ad = plat_load(afn, &an);
		if (ad) {
			std::string txt((const char *)ad, an); free(ad);
			size_t pos = 0, ri = 0;
			while (pos < txt.size()) {
				size_t e = txt.find('\n', pos); if (e == std::string::npos) e = txt.size();
				std::vector<std::string> f; size_t q = pos;
				while (true) { size_t t = txt.find('\t', q); if (t == std::string::npos || t >= e) { f.push_back(txt.substr(q, e - q)); break; } f.push_back(txt.substr(q, t - q)); q = t + 1; }
				pos = e + 1;
				if (f[0] == "T" && f.size() >= 7) { // audio trigger: T room type x y w h key=value...
					for (Room &rm : m.rooms) if (rm.name == f[1]) {
						Room::AudTrig t; t.type = f[2] == "musicTrigger" ? 1 : f[2] == "altMusicTrigger" ? 2 : f[2] == "musicFadeTrigger" ? 3 : 4;
						t.x = atoi(f[3].c_str()); t.y = atoi(f[4].c_str()); t.w = atoi(f[5].c_str()); t.h = atoi(f[6].c_str());
						for (size_t k = 7; k < f.size(); k++) {
							size_t eq = f[k].find('='); if (eq == std::string::npos) continue;
							std::string key = f[k].substr(0, eq), val = f[k].substr(eq + 1);
							if (key == "track") t.track = val; else if (key == "parameter") t.parameter = val; else if (key == "direction") t.dir = val;
							else if (key == "resetOnLeave") t.reset = val == "True" || val == "true" || val == "1";
							else if (key == "progress") t.progress = atoi(val.c_str());
							else if (key == "fadeA") t.fadeA = (float)atof(val.c_str()); else if (key == "fadeB") t.fadeB = (float)atof(val.c_str());
							else if (key == "from") t.from = (float)atof(val.c_str()); else if (key == "to") t.to = (float)atof(val.c_str());
						}
						rm.audTrig.push_back(t); break;
					}
					continue;
				}
				if (ri >= m.rooms.size() || f.size() < 10) continue;
				Room &rm = m.rooms[ri++];
				rm.audMusic = f[1]; rm.audAlt = f[2]; rm.audAmb = f[3];
				for (int k = 0; k < 4; k++) rm.audLayer[k] = f[4].size() > (size_t)k && f[4][k] == '1';
				rm.audProgress = f[5].empty() ? -1 : atoi(f[5].c_str()); rm.audAmbProgress = f[6].empty() ? -1 : atoi(f[6].c_str());
				rm.audWhisper = f[7] == "1"; rm.audDelayAlt = f[8] == "1"; rm.audUnderwater = f[9] == "1"; rm.disableDown = f.size() > 10 && f[10] == "1"; rm.space = f.size() > 11 && f[11] == "1";
			}
		}
	}
	map = std::move(m);
	tileCacheInvalidate();
	game_log("map %s (%d rooms)", name, nr);
	return true;
}

int wbBgRoom = -1; bool wbPlayerBehind = false; // WhiteBlock (whiteblock.cpp): the room whose background tiles act as a Solid; the player is drawn behind them
// Audio: SolidTiles.SurfaceSoundIndexAt - SurfaceIndex of the solid tile under a world pixel, -1 if none ('k' core tiles depend on the core mode)
int coreMode = 0;
int surfaceIndexAt(int px, int py) {
	int tx = (int)floorf(px / 8.0f) - map.TX, ty = (int)floorf(py / 8.0f) - map.TY;
	if (map.surf.empty() || tx < 0 || ty < 0 || tx >= map.W || ty >= map.H) return -1;
	int ci = map.index[(ty >> 4) * map.CW + (tx >> 4)];
	if (ci < 0) return -1;
	int v = map.surf[(size_t)ci * 256 + (ty & 15) * 16 + (tx & 15)];
	if (v == 255) return coreMode == 1 ? 37 : coreMode == 2 ? 36 : 3; // SolidTiles.CoreTileSurfaceIndex
	return v ? v : -1;
}
char tileBoxType(int x, int y, char dflt) { for (auto &b : map.tileBoxes) if (b.x == x && b.y == y) return b.c; return dflt; }
bool tilesRect(int l, int t, int r, int b) {
	if (r <= l || b <= t) return false;
	int tx0 = (int)floorf(l / 8.0f), tx1 = (int)floorf((r - 1) / 8.0f);
	int ty0 = (int)floorf(t / 8.0f), ty1 = (int)floorf((b - 1) / 8.0f);
	for (int ty = ty0; ty <= ty1; ty++)
		for (int tx = tx0; tx <= tx1; tx++)
			if (solidTile(tx, ty)) return true;
	return false;
}
int roomAt(int px, int py) {
	for (size_t i = 0; i < map.rooms.size(); i++) {
		const Room &r = map.rooms[i];
		if (px >= r.left() && px < r.right() && py >= r.top() && py < r.bottom()) return (int)i;
	}
	return -1;
}
