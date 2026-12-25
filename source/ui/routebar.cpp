// routebar.cpp - the gameplay bottom screen's route ladder (left) and room minimap (right). Display only: nothing here touches the simulation.
// Ladder: one node per checkpoint segment (Start, then AreaData.Mode[].Checkpoints; ckptTable in checkpoints.cpp) with the chapter's Dialog name and the berries of that
// segment (StrawberriesByCheckpoint, <map>.sb, collected = save ledger + this session). A segment's leg fills with the share of its main-route rooms visited
// (<map>.rte from tools/route.py; it only ever grows, and a segment is full once the next checkpoint is reached or the chapter is complete).
// Minimap: the map's own room rectangles, lit as they are visited (Session.LevelFlags = lvlVisited), the current room in gold with a blinking player dot, a flag on
// every checkpoint reached. A map without checkpoints (prologue, C-sides, epilogue, Farewell) gets a wider minimap and no ladder.
// Options > "Bottom screen map" off (settings.HideMinimap): the minimap and its map bounds are skipped entirely; the title row, ladder and counters stay where they are.
#include "game_internal.h"
RouteData rbRoute;
struct RouteBox { int mapIdx = -1; size_t nRooms = 0; int minX = 0, minY = 0, maxX = 1, maxY = 1; };
static RouteBox rbBox;
static void rbPrepare() {
	if (rbRoute.mapIdx != mapIndex || rbRoute.nRooms != map.rooms.size()) {
		rbRoute = RouteData(); rbRoute.mapIdx = mapIndex; rbRoute.nRooms = map.rooms.size();
		const std::vector<CkptDef> *l = ckptList(mapIndex);
		char nm[96]; snprintf(nm, sizeof nm, "%s.rte", mapNames[mapIndex]); size_t n;
		if (l && !l->empty()) if (uint8_t *d = plat_load(nm, &n)) {
			std::string t((const char *)d, n); free(d);
			rbRoute.nSeg = (int)l->size() + 1; rbRoute.seg.assign(map.rooms.size(), -1); rbRoute.mainFlag.assign(map.rooms.size(), 0);
			size_t p = 0; bool ok = true;
			while (p < t.size()) {
				size_t e = t.find('\n', p); if (e == std::string::npos) e = t.size();
				int r, s, m; if (sscanf(t.substr(p, e - p).c_str(), "R %d %d %d", &r, &s, &m) == 3) { if (r < 0 || r >= (int)map.rooms.size() || s < 0 || s >= rbRoute.nSeg) ok = false; else { rbRoute.seg[(size_t)r] = (int8_t)s; rbRoute.mainFlag[(size_t)r] = (int8_t)m; } }
				p = e + 1;
			}
			if (ok) { rbRoute.has = true; rbRoute.mainTot.assign((size_t)rbRoute.nSeg, 0); rbRoute.ownTot.assign((size_t)rbRoute.nSeg, 0); for (size_t i = 0; i < map.rooms.size(); i++) if (rbRoute.seg[i] >= 0) { rbRoute.ownTot[(size_t)rbRoute.seg[i]]++; if (rbRoute.mainFlag[i]) rbRoute.mainTot[(size_t)rbRoute.seg[i]]++; } }
		}
	}
	if (!settings.HideMinimap && (rbBox.mapIdx != mapIndex || rbBox.nRooms != map.rooms.size())) { // only the minimap reads the bounds
		rbBox = RouteBox(); rbBox.mapIdx = mapIndex; rbBox.nRooms = map.rooms.size();
		bool first = true;
		for (const Room &r : map.rooms) { if (first) { rbBox.minX = r.left(); rbBox.minY = r.top(); rbBox.maxX = r.right(); rbBox.maxY = r.bottom(); first = false; continue; }
			if (r.left() < rbBox.minX) rbBox.minX = r.left(); if (r.top() < rbBox.minY) rbBox.minY = r.top(); if (r.right() > rbBox.maxX) rbBox.maxX = r.right(); if (r.bottom() > rbBox.maxY) rbBox.maxY = r.bottom(); }
		if (rbBox.maxX <= rbBox.minX) rbBox.maxX = rbBox.minX + 1; if (rbBox.maxY <= rbBox.minY) rbBox.maxY = rbBox.minY + 1;
	}
}
void rbWarm() { rbPrepare(); modeStrawSlots(mapIndex); }
static const uint32_t RB_GOLD = 0xFFCE76FFu, RB_TEAL = 0x72F6DEFFu, RB_DIM = 0xB7CBEDFFu, RB_GREY = 0x43547BFFu, RB_PALE = 0x8BC9E8FFu, RB_EDGE = 0x355A82FFu;
static void rbBerryText(float xr, float y, int got, int tot) { // "3/7" right aligned at xr, gold when the segment is complete
	char b[16]; snprintf(b, sizeof b, "%d/%d", got, tot); float sc = 0.20f; float w = textWidth(b, sc);
	drawTextShadow(b, xr - w, y, sc, got >= tot ? RB_GOLD : 0xFFFFFFFFu);
	btIcon("gui/collectables/strawberry", xr - w - 13.f, y - 1.f, 0.72f);
}
// The player dot is the one part of the minimap that moves: rbMinimap records where the map was laid out and which flags it drew, so that the dot (and the flags, which
// lie over it) can be drawn again over the cached static layer (rbRenderOverlay).
static struct { bool on = false; float ox = 0, oy = 0, sc = 0; } rbMapAt;
static std::vector<std::pair<float, float>> rbFlags;
static void rbDot() {
	if (curRoom < 0 || curRoom >= (int)map.rooms.size()) return;
	float px = floorf(rbMapAt.ox + (player.x - rbBox.minX) * rbMapAt.sc), py = floorf(rbMapAt.oy + (player.y - rbBox.minY) * rbMapAt.sc);
	if ((int)(uiTime * 3.f) % 2 == 0) {
		rect(px - 4, py, 9, 1, 0xFFFFFFBBu); rect(px, py - 4, 1, 9, 0xFFFFFFBBu);
	}
	rect(px - 2, py - 2, 5, 5, 0x262146FFu); rect(px - 1, py - 1, 3, 3, 0xFFFFFFFFu);
}
static void rbFlag(float x, float y) { rect(x, y - 7.f, 1.f, 8.f, 0xFFFFFFFFu); rect(x + 1.f, y - 7.f, 5.f, 3.f, RB_GOLD); }
static void rbMinimap(float bx, float by, float bw, float bh, int nCk, bool dot) {
	// Sparse survey grid, under the rooms and clear of the map margins.
	for (int y = 10; y < bh; y += 16) for (int x = 10; x < bw; x += 16)
		rect(bx + x, by + y, 1, 1, 0x475679FFu);
	const float pad = 9.f; float sw = (float)(rbBox.maxX - rbBox.minX), sh = (float)(rbBox.maxY - rbBox.minY);
	float sc = fminf((bw - 2 * pad) / sw, (bh - 2 * pad) / sh);
	float ox = bx + (bw - sw * sc) * 0.5f, oy = by + (bh - sh * sc) * 0.5f;
	rbMapAt.on = true; rbMapAt.ox = ox; rbMapAt.oy = oy; rbMapAt.sc = sc;
	auto mx = [&](float x) { return ox + (x - (float)rbBox.minX) * sc; }; auto my = [&](float y) { return oy + (y - (float)rbBox.minY) * sc; };
	int startSeg = 0; const std::vector<CkptDef> *l = ckptList(mapIndex);
	int startIdx = (l && !startCheckpoint.empty()) ? ckptIndex(mapIndex, startCheckpoint.c_str()) : -1;
	for (size_t i = 0; i < map.rooms.size(); i++) {
		const Room &r = map.rooms[i];
		float x = mx((float)r.left()), y = my((float)r.top()), w = fmaxf((float)r.w * sc, 2.f), h = fmaxf((float)r.h * sc, 2.f);
		bool vis = lvlVisited.count(r.name) != 0;
		if (!vis && rbRoute.has && startIdx >= 0 && rbRoute.seg[i] >= 0 && rbRoute.seg[i] <= startIdx && rbRoute.mainFlag[i]) vis = true; // started from a checkpoint: the route before it counts as walked
		if (vis) { rect(x, y, w, h, RB_EDGE); if (w >= 4 && h >= 4) rect(x + 1, y + 1, w - 2, h - 2, RB_PALE); else rect(x, y, w, h, RB_PALE); }
		else rect(x, y, w, h, 0x374669FFu);
	}
	(void)startSeg;
	if (curRoom >= 0 && curRoom < (int)map.rooms.size()) {
		const Room &r = map.rooms[(size_t)curRoom]; float x = mx((float)r.left()), y = my((float)r.top()), w = fmaxf((float)r.w * sc, 3.f), h = fmaxf((float)r.h * sc, 3.f);
		rect(x, y, w, h, RB_GOLD);
		if (dot) rbDot();
	}
	if (l) for (size_t k = 0; k < l->size(); k++) { // a flag on each checkpoint room that was reached
		bool reached = lvlVisited.count((*l)[k].level) != 0;
		if ((int)k <= startIdx) reached = true;
		if (!reached) continue;
		for (size_t i = 0; i < map.rooms.size(); i++) if (map.rooms[i].name == (*l)[k].level) { float x = mx((float)map.rooms[i].left()), y = my((float)map.rooms[i].top());
			rbFlag(x, y); rbFlags.push_back({x, y}); break; }
	}
	(void)nCk;
}
// The route ladder. x0..x1 is the column, y0 the first node's y, y1 the last node's y.
static void rbLadder(float x0, float x1, float y0, float y1) {
	const std::vector<CkptDef> *l = ckptList(mapIndex); int n = rbRoute.nSeg;
	int startIdx = (!startCheckpoint.empty()) ? ckptIndex(mapIndex, startCheckpoint.c_str()) : -1;
	int cur = 0; // segment in progress = after the furthest checkpoint reached
	for (int k = 0; k < (int)l->size(); k++) if (lvlVisited.count((*l)[(size_t)k].level) || k <= startIdx) cur = k + 1;
	if (sess.completed) cur = n; // every segment done
	// berries per segment
	const std::vector<StrawSlot> &slots = modeStrawSlots(mapIndex); const AreaSave &sv = areaSave(mapIndex);
	std::vector<int> tot((size_t)n, 0), got((size_t)n, 0);
	for (const StrawSlot &s : slots) { if (s.cp < 0 || s.cp >= n) continue; tot[(size_t)s.cp]++; uint32_t id = (uint32_t)(s.room << 16 | s.ent); bool have = false;
		for (int i = 0; i < sv.nBerries && !have; i++) if (sv.berries[i] == id) have = true;
		for (size_t i = 0; i < sess.berries.size() && !have; i++) if (sess.berries[i] == id) have = true;
		if (have) got[(size_t)s.cp]++; }
	float sp = n > 1 ? (y1 - y0) / (float)(n - 1) : 0.f; if (sp > 30.f) { sp = 30.f; y0 = floorf((y0 + y1 - sp * (n - 1)) * 0.5f); }
	const float nx = x0 + 6.f; // node centre
	for (int i = 0; i < n; i++) { // legs first (under the nodes)
		float ya = y0 + sp * (float)i, yb = i + 1 < n ? ya + sp : ya + 7.f; // the last node gets a short stub (the way on to the chapter's end)
		rect(nx - 1.f, ya, 2.f, yb - ya, RB_GREY);
		float f = 0.f;
		if (i < cur) f = 1.f;
		else if (i == cur) { int vm = 0, vo = 0; bool useMain = rbRoute.mainTot[(size_t)i] >= 3; int den = useMain ? rbRoute.mainTot[(size_t)i] : rbRoute.ownTot[(size_t)i];
			for (size_t r = 0; r < map.rooms.size(); r++) if (rbRoute.seg[r] == i && lvlVisited.count(map.rooms[r].name)) { vo++; if (rbRoute.mainFlag[r]) vm++; }
			f = den > 0 ? (float)(useMain ? vm : vo) / (float)den : 0.f; if (f > 0.9f) f = 0.9f; if (f < 0.08f) f = 0.08f; }
		if (f > 0.f) rect(nx - 1.f, ya, 2.f, (yb - ya) * f, i < cur ? RB_GOLD : RB_TEAL);
	}
	for (int i = 0; i < n; i++) {
		float y = y0 + sp * (float)i; bool reached = i <= cur;
		uint32_t col = !reached ? RB_GREY : i < cur ? RB_GOLD : RB_TEAL;
		if (i == cur) {
			rect(x0 + 15, y - 7, x1 - x0 - 13, 15, 0x1B415AFFu);
			rect(nx - 5, y - 2, 10, 4, col); rect(nx - 2, y - 5, 4, 10, col);
		}
		rect(nx - 3, y - 3, 6, 6, col); rect(nx - 1, y - 1, 2, 2, 0x121933FFu);
		std::string lab = i == 0 ? dialogClean("overworld_start") : dialogClean((*l)[(size_t)i - 1].name);
		float lx = nx + 12.f, sc = 0.21f, room = x1 - lx - (tot[(size_t)i] ? 42.f : 0.f); float w = textWidth(lab.c_str(), sc); if (w > room && room > 20.f) sc *= room / w;
		drawText(lab.c_str(), lx, y - 32.f * sc, sc, i == cur ? RB_TEAL : reached ? 0xFFFFFFFFu : RB_DIM);
		if (tot[(size_t)i] > 0) rbBerryText(x1, y - 6.f, got[(size_t)i], tot[(size_t)i]);
	}
}
static float rbClockSlot(float sc) { // the widest "HH:MM:SS.fff" (hudFmtTime) the font can draw: every digit as the widest one
	float w = 0.f;
	for (char d = '0'; d <= '9'; d++) { char t[] = "00:00:00.000"; for (char *c = t; *c; c++) if (*c == '0') *c = d; w = fmaxf(w, textWidth(t, sc)); }
	return w;
}
// The whole gameplay panel (everything between the title row and the Retry button) is drawn in two parts: what changes every frame (rbRenderLive: clock, battery, file
// clock) and everything else, which hud.cpp can keep in a render target (rbRenderStatic into it; rbRenderLive before it and rbRenderOverlay after it, on the screen).
static float rbBattWidth(int batt) { return batt >= 0 ? textWidth("100%", 0.22f) + 4.f + 20.f : 0.f; }
static void rbTitle(float timeRight) {
	int c = chapterOfMap(mapIndex); char key[16]; snprintf(key, sizeof key, "AREA_%d", c);
	std::string title = dialogClean(key);
	bool charging = false; float bw = rbBattWidth(plat_battery(&charging));
	float tsc = 0.29f, slot = rbClockSlot(0.26f); float avail = timeRight - 29.f - slot - 8.f - (bw > 0.f ? bw + 10.f : 0.f), w = textWidth(title.c_str(), tsc); if (w > avail && avail > 40.f) tsc *= avail / w;
	// A four-point summit star beside the chapter name.
	rect(15, 10, 2, 12, RB_GOLD); rect(10, 15, 12, 2, RB_GOLD);
	rect(13, 13, 6, 6, RB_GOLD); rect(15, 15, 2, 2, 0xFFFFFFFFu);
	drawTextShadow(title.c_str(), 29, 16 - tsc * 32, tsc, 0xFFFFFFFFu);
}
void rbRenderLive(float timeRight) {
	char tm[40]; hudFmtTime(sess.time, tm, sizeof tm);
	// port addition (Henrique): the console battery left of the clock, a percentage and an icon (outline, tip, fill by charge; green while charging, red at 15 % or less).
	// Its place is fixed: laid out against the widest clock and "100%", so neither the running clock nor the charge moves it (or rescales the title).
	bool charging = false; int batt = plat_battery(&charging); char bt[16] = ""; float bw = rbBattWidth(batt);
	if (batt >= 0) snprintf(bt, sizeof bt, "%d%%", batt);
	float tw = textWidth(tm, 0.26f), slot = rbClockSlot(0.26f);
	drawTextShadow(tm, timeRight - tw, 7, 0.26f, 0xFFFFFFFFu);
	if (batt >= 0) {
		float bx = timeRight - slot - 10.f - bw, by = 12.f; // icon: 16 x 8 body + 2 x 4 tip
		uint32_t fill = charging ? 0x6CE05AFFu : batt <= 15 ? 0xFF4040FFu : 0xFFFFFFFFu;
		rect(bx, by, 16, 1, 0xFFFFFFFFu); rect(bx, by + 7, 16, 1, 0xFFFFFFFFu); rect(bx, by, 1, 8, 0xFFFFFFFFu); rect(bx + 15, by, 1, 8, 0xFFFFFFFFu); rect(bx + 16, by + 2, 2, 4, 0xFFFFFFFFu);
		int fw = (batt * 12 + 50) / 100; if (fw > 0) rect(bx + 2, by + 2, (float)fw, 4, fill);
		drawTextShadow(bt, bx + 22.f, 9, 0.22f, fill);
	}
	if (settings.SpeedrunClock == 2) { char ft[40]; hudFmtTime(prof.time, ft, sizeof ft); drawTextShadow(ft, timeRight - textWidth(ft, 0.2f), 21, 0.2f, RB_DIM); } // the file clock (Speedrun Clock: File)
}
static void rbBody(bool dot) {
	rbMapAt.on = false; rbFlags.clear();
	const bool zh = langIndex == LANG_ZH;
	// Fixed bands leave the map and counters in the same place when changing rooms.
	if (rbRoute.has || !settings.HideMinimap) {
		rect(10, 35, 300, 106, 0x101B38EDu);
		rect(10, 35, 300, 1, 0x50618AFFu);
		if (rbRoute.has) rbLadder(14, settings.HideMinimap ? 300 : 142, 44, 131);
		if (!settings.HideMinimap) {
			if (rbRoute.has) rect(150, 42, 1, 92, 0x384970FFu);
			rbMinimap(rbRoute.has ? 151 : 10, 36, rbRoute.has ? 159 : 300, 105, 0, dot);
		}
	}
	rect(10, 145, 300, 43, 0x101B38F5u);
	for (int x : {110, 210}) rect(x, 151, 1, 31, 0x36496BFFu);
	const char *skull = hudSkullSide() == 0 ? "gui/collectables/skullBlue" : hudSkullSide() == 1 ? "gui/collectables/skullRed" : "gui/collectables/skullGold";
	auto deaths = [&](float x, const char *label, int n) {
		std::string num = journalDeaths(n);
		float sc = fminf(0.22f, 40.f / fmaxf(1, textWidth(num.c_str(), 1.f)));
		btIcon(skull, x, 150, 0.82f);
		drawText(label, x + 15, 150, zh ? 0.2f : 0.17f, RB_DIM);
		drawText(num.c_str(), x + 86 - textWidth(num.c_str(), sc), 156 - 32 * sc, sc, 0xFFFFFFFFu);
	};
	deaths(16, zh ? "房间" : "Room", deathsInLevel);
	deaths(116, zh ? "本次" : "Session", sess.deaths);
	deaths(216, zh ? "章节" : "Chapter", (int)areaSave().deaths);
	int hearts = 0, cass = 0; hudTotal(&hearts, &cass);
	btIcon("gui/collectables/strawberry", 33, 168, 1.f);
	hudDrawHeart(134, 176, sess.heart || areaSave().heart);
	hudDrawCas(235, 176);
	auto count = [](float x, int n, uint32_t color) {
		char text[16]; snprintf(text, sizeof text, "x %d", n);
		drawText(text, x, 168, 0.24f, color);
	};
	count(53, prof.totalBerries, 0xFFA1B8FFu);
	count(153, hearts, RB_TEAL);
	count(253, cass, RB_GOLD);
}
// The panel drawn directly (no cached layer).
void rbRender(float timeRight) {
	rbPrepare();
	rbTitle(timeRight);
	rbRenderLive(timeRight);
	rbBody(true);
}
void rbRenderStatic(float timeRight) { rbPrepare(); rbTitle(timeRight); rbBody(false); }
void rbRenderOverlay() { // the player dot over the cached minimap, then the flags again (they lie over the dot; opaque, so redrawing them changes nothing else)
	if (!rbMapAt.on) return;
	rbDot();
	for (const std::pair<float, float> &f : rbFlags) rbFlag(f.first, f.second);
}
// A signature of everything rbRenderStatic reads: the cached layer is redrawn when it changes.
uint64_t rbLayerKey() {
	uint64_t h = 1469598103934665603ull; // FNV-1a
	auto add = [&](const void *p, size_t n) { const uint8_t *b = (const uint8_t *)p; for (size_t i = 0; i < n; i++) h = (h ^ b[i]) * 1099511628211ull; };
	auto num = [&](uint64_t v) { add(&v, sizeof v); };
	auto str = [&](const std::string &v) { num(v.size()); add(v.data(), v.size()); };
	bool charging = false; int batt = plat_battery(&charging);
	int hearts = 0, cass = 0; hudTotal(&hearts, &cass);
	const AreaSave &sv = areaSave(mapIndex);
	num((uint64_t)mapIndex); num(map.rooms.size()); num((uint64_t)curRoom); if (curRoom >= 0 && curRoom < (int)map.rooms.size()) str(map.rooms[(size_t)curRoom].name);
	num((uint64_t)(uintptr_t)dialogPath()); num(uiHires); num(plat_zoomOn); num(batt >= 0); num(settings.HideMinimap);
	num((uint64_t)hearts); num((uint64_t)cass); num(sess.heart || areaSave().heart != 0);
	num((uint64_t)deathsInLevel); num((uint64_t)sess.deaths); num((uint64_t)areaSave().deaths); num((uint64_t)prof.totalBerries);
	str(startCheckpoint); num(sess.completed);
	num(lvlVisited.size()); for (const std::string &n : lvlVisited) str(n);
	num((uint64_t)sv.nBerries); for (int i = 0; i < sv.nBerries; i++) num(sv.berries[i]);
	num(sess.berries.size()); for (size_t i = 0; i < sess.berries.size(); i++) num(sess.berries[i]);
	return h;
}
