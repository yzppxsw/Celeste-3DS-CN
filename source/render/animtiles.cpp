// animtiles.cpp - AnimatedTiles.cs / AnimatedTilesBank.cs: the animated grass tops that ForegroundTiles.xml (sprites="grass_top_a" / "dead_top_a" on tilesets h and l)
// lays over the map-wide SolidTiles. tools/convert.py writes <map>.ani (the bank from Graphics/AnimatedTiles.xml and the overlay cell list, in the column-major
// order AnimatedTiles.RenderAt walks them). Update / Render follow the original: only the tiles of the camera clip (+1 tile) advance and draw, Frame += DT / Delay,
// the frame shown is (int)Frame % Frames.Length. Deviation: each tile's start frame (Calc.Random.Next(Frames.Length)) is a position hash, Calc.Random is time-seeded in the game.
// Only the map-wide SolidTiles overlay is stored: AnimatedTiles of tile-box entities (Autotiler.GenerateBox) and BackgroundTiles carry none in the A/B/C maps' tilesets.
#include "game_internal.h"

struct AniTile { int x, y; uint8_t anim; float frame; };
std::vector<AniAnim> aniBank; static std::vector<AniTile> aniTiles;

void aniTilesLoad(const char *name) { // <map>.ani; a missing file just means no overlays
	aniBank.clear(); aniTiles.clear();
	char fn[64]; snprintf(fn, sizeof fn, "%s.ani", name); size_t n; uint8_t *d = plat_load(fn, &n);
	if (!d) return;
	if (n < 8 || memcmp(d, "CAN1", 4)) { free(d); return; }
	Reader r(d, n); r.p = 4;
	uint32_t na = r.get<uint32_t>();
	for (uint32_t i = 0; i < na; i++) {
		AniAnim a; int ln = r.get<uint8_t>(); r.p += (size_t)ln; // the animation name (the cells reference it by index)
		a.delay = r.get<float>(); a.px = r.get<float>(); a.py = r.get<float>(); a.ox = r.get<float>(); a.oy = r.get<float>();
		int nf = r.get<uint8_t>();
		for (int k = 0; k < nf; k++) { int l2 = r.get<uint8_t>(); std::string s((const char *)d + r.p, (size_t)l2); r.p += (size_t)l2; a.frames.push_back(findSub(s.c_str())); }
		aniBank.push_back(a);
	}
	uint32_t nt = r.get<uint32_t>();
	for (uint32_t i = 0; i < nt; i++) {
		AniTile t; t.x = r.get<int32_t>(); t.y = r.get<int32_t>(); t.anim = r.get<uint8_t>();
		size_t fc = t.anim < aniBank.size() ? aniBank[t.anim].frames.size() : 1;
		t.frame = (float)(((uint32_t)(t.x * 73856093) ^ (uint32_t)(t.y * 19349663)) % (uint32_t)(fc ? fc : 1)); // Calc.Random.Next(animation.Frames.Length)
		aniTiles.push_back(t);
	}
	free(d);
}
// GetClippedRenderTiles(1): the tile columns / rows of the camera (+1) -> the first / last overlay cell of the (column-major) list
static void aniTilesClip(float cx, float cy, int &l, int &t, int &r, int &b) {
	l = (int)fmaxf(0.f, floorf(cx / 8.f) - (float)map.TX - 1.f); t = (int)fmaxf(0.f, floorf(cy / 8.f) - (float)map.TY - 1.f);
	r = (int)fminf((float)map.W, ceilf((cx + (float)VIEW_W) / 8.f) - (float)map.TX + 1.f); b = (int)fminf((float)map.H, ceilf((cy + (float)VIEW_H) / 8.f) - (float)map.TY + 1.f);
}
static size_t aniFirst(int l) { size_t lo = 0, hi = aniTiles.size(); while (lo < hi) { size_t m = (lo + hi) / 2; if (aniTiles[m].x < l) lo = m + 1; else hi = m; } return lo; }
void aniTilesUpdate(float cx, float cy) { // AnimatedTiles.Update
	if (aniTiles.empty()) return;
	int l, t, r, b; aniTilesClip(cx, cy, l, t, r, b);
	for (size_t i = aniFirst(l); i < aniTiles.size() && aniTiles[i].x < r; i++) {
		AniTile &a = aniTiles[i]; if (a.y < t || a.y >= b || a.anim >= aniBank.size()) continue;
		a.frame += DT / aniBank[a.anim].delay;
	}
}
void aniTilesRender(float cx, float cy) { // AnimatedTiles.RenderAt (after the SolidTiles' TileGrid: the component is added after it)
	if (aniTiles.empty()) return;
	int l, t, r, b; aniTilesClip(cx, cy, l, t, r, b);
	for (size_t i = aniFirst(l); i < aniTiles.size() && aniTiles[i].x < r; i++) {
		const AniTile &a = aniTiles[i]; if (a.y < t || a.y >= b || a.anim >= aniBank.size()) continue;
		const AniAnim &an = aniBank[a.anim]; if (an.frames.empty()) continue;
		int s = an.frames[(size_t)(int)a.frame % an.frames.size()]; if (s < 0) continue;
		float wx = (float)((a.x + map.TX) * 8) + an.px + (0.5f) * 8.f, wy = (float)((a.y + map.TY) * 8) + an.py + 0.5f * 8.f; // position + offset + (i + 0.5, j + 0.5) * 8
		drawSub(s, floorf(wx - cx), floorf(wy - cy), an.ox, an.oy);
	}
}

// IceTileOverlay (LevelLoader adds it in area 9, depth -10010: over the foreground tiles): while the Core is cold, an ice surface over every solid tile that has air above it.
static float iceAlpha = 0.f;
void iceTilesUpdate() { if (mapNames[mapIndex][0] != '9') { iceAlpha = 0.f; return; } iceAlpha = approach(iceAlpha, sessCoreMode == 2 ? 1.f : 0.f, DT * 4.f); } // Level.CoreMode == Cold
void iceTilesRender(float cx, float cy) {
	if (iceAlpha <= 0.f || mapNames[mapIndex][0] != '9') return;
	static int surf[2] = {-2, -2};
	if (surf[0] == -2) { surf[0] = findSub("scenery/iceSurface00"); surf[1] = findSub("scenery/iceSurface01"); }
	int count = (surf[0] >= 0) + (surf[0] >= 0 && surf[1] >= 0); if (count == 0) return;
	int l = (int)(floorf((cx - (float)(map.TX * 8)) / 8.f) - 1.f), t = (int)(floorf((cy - (float)(map.TY * 8)) / 8.f) - 1.f);
	int r = (int)(ceilf((cx + (float)VIEW_W - (float)(map.TX * 8)) / 8.f) + 1.f), b = (int)(ceilf((cy + (float)VIEW_H - (float)(map.TY * 8)) / 8.f) + 1.f);
	float a = plat_alpha; plat_alpha = iceAlpha;
	for (int i = l; i < r; i++) for (int j = t; j < b; j++) {
		bool here = i >= 0 && j >= 0 && i < map.W && j < map.H && map.solid(i, j), above = j - 1 >= 0 && i >= 0 && i < map.W && j - 1 < map.H && map.solid(i, j - 1); // SolidsData.SafeCheck != '0': out of range reads as '0'
		if (!here || above) continue;
		int index = ((i * 5 + j * 17) % count + count) % count;
		drawSub(surf[index], floorf((float)((map.TX + i) * 8) - cx), floorf((float)((map.TY + j) * 8) - cy), 0.f, 0.f);
	}
	plat_alpha = a;
}
